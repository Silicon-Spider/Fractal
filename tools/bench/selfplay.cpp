// Fractal - tools/bench/selfplay.cpp
//
// NM16's self-play games (tools/bench/selfplay.hpp, whose header comment says what they are,
// with the spec's sections and the delegate's decisions). New code written for Fractal, from the
// spec's text, the delegate's decisions and the session's design brief. It drives the engine
// object only through its public interface and implements no rule.

#include "selfplay.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fractal/bench.hpp"
#include "fractal/net_file.hpp"
#include "fractal/search.hpp"
#include "fractal/turn_finder.hpp"
#include "t5d/check.hpp"
#include "t5d/movegen.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/pgn.hpp"
#include "t5d/timeline.hpp"
#include "t5d/turngen.hpp"

namespace fractal::selfplay {

using t5d::GameState;
using t5d::Move;

// ==== A. The generator of draws =====================================================

std::uint64_t Draws::next() noexcept {
  state_ += kGolden;
  std::uint64_t z = state_;
  z = (z ^ (z >> 30)) * kMixA;
  z = (z ^ (z >> 27)) * kMixB;
  return z ^ (z >> 31);
}

std::uint64_t Draws::below(std::uint64_t n) {
  if (n == 0) throw std::invalid_argument("selfplay: a draw among no values");
  return next() % n;
}

std::uint64_t game_seed(std::uint64_t run_seed, std::uint64_t game) noexcept { return run_seed ^ (kGameSeedFactor * (game + 1)); }

// ==== B. The games ===================================================================

const char* source_kind_name(SourceKind k) noexcept {
  switch (k) {
    case SourceKind::Plain: return "set-up start";
    case SourceKind::Opening: return "set-up and opening";
    case SourceKind::Record: return "t0database";
  }
  return "?";
}

SourceKind source_kind(std::uint64_t game) noexcept {
  if (game < kPlainGames) return SourceKind::Plain;
  if (game < kSetUpGames) return SourceKind::Opening;
  return SourceKind::Record;
}

bool in_slice(std::uint64_t game) noexcept { return game % kSliceEvery == 0; }

std::uint64_t jittered_nodes(std::uint64_t nodes, std::uint64_t r) noexcept { return nodes * (kJitterBase + r) / 100; }

std::vector<std::uint64_t> game_budgets(std::uint64_t run_seed, std::uint64_t nodes, std::uint64_t game, std::uint64_t refused) {
  const SourceKind kind = source_kind(game);
  if (kind == SourceKind::Plain) return {nodes};
  if (refused > static_cast<std::uint64_t>(kMostRefusals)) throw std::invalid_argument("selfplay: more starts refused than a run allows");
  // The stream's values in order, drawn as far as a position asks for one.
  Draws d(game_seed(run_seed, game));
  std::vector<std::uint64_t> raw;
  const auto value = [&d, &raw](std::uint64_t at) {
    while (raw.size() <= static_cast<std::size_t>(at)) raw.push_back(d.next());
    return raw[static_cast<std::size_t>(at)];
  };
  // Where a start's draws may begin, after each refused start (draw_start's order): a record
  // start draws its record, its turn and its jitter; an opening start its jitter, its k and one
  // value for each opening turn played, k of them, or fewer when the opening came short.
  std::set<std::uint64_t> begins = {0};
  for (std::uint64_t i = 0; i < refused; ++i) {
    std::set<std::uint64_t> after;
    for (const std::uint64_t p : begins) {
      if (kind == SourceKind::Record) {
        after.insert(p + 3);
        continue;
      }
      const std::uint64_t k = kOpeningLeast + value(p + 1) % (kOpeningMost - kOpeningLeast + 1);
      for (std::uint64_t j = 0; j <= k; ++j) after.insert(p + 2 + j);
    }
    begins = std::move(after);
  }
  std::set<std::uint64_t> budgets;
  for (const std::uint64_t p : begins) {
    const std::uint64_t jitter_at = kind == SourceKind::Record ? p + 2 : p;
    budgets.insert(jittered_nodes(nodes, value(jitter_at) % kJitterDraws));
  }
  return {budgets.begin(), budgets.end()};
}

namespace {

std::string file_text(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + p.string());
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

// The fields of a line of a TSV file: every tab starts a new one.
std::vector<std::string> split_tabs(const std::string& line) {
  std::vector<std::string> fields(1);
  for (const char c : line) {
    if (c == '\t') {
      fields.emplace_back();
    } else {
      fields.back().push_back(c);
    }
  }
  return fields;
}

int whole(const std::string& text, const std::string& where) {
  if (text.empty() || text.size() > 9) throw std::runtime_error(where + ": not a game number: '" + text + "'");
  int v = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') throw std::runtime_error(where + ": not a game number: '" + text + "'");
    v = v * 10 + (c - '0');
  }
  return v;
}

std::string record_name(int number) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "t0db-%04d", number);
  return buf;
}

}  // namespace

Sources setup_sources() {
  Sources s;
  const auto positions = bench_positions();
  if (positions.size() < static_cast<std::size_t>(kSetUps)) throw std::runtime_error("selfplay: the bench holds fewer than 16 positions");
  for (std::size_t i = 0; i < static_cast<std::size_t>(kSetUps); ++i) {
    ReadResult<GamePosition> r = parse_position(positions[i].arguments);
    if (!r.ok()) throw std::runtime_error("selfplay: the bench's position " + std::string(positions[i].name) + ": " + r.error);
    if (r.value->start.variant == nullptr || r.value->start.variant->name != positions[i].name || !r.value->turns.empty()) {
      throw std::runtime_error("selfplay: the bench's position " + std::string(positions[i].name) + " is not that set-up's start");
    }
    s.setup_names.emplace_back(positions[i].name);
    s.setups.push_back(std::move(*r.value));
  }
  return s;
}

void load_records(Sources& sources, const std::string& records_dir, const std::string& split_tsv, const std::string& variants_tsv) {
  // The split: game_num, set, cluster, usable.
  std::vector<int> usable;
  {
    std::istringstream in(file_text(split_tsv));
    std::string line;
    bool header = false;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.empty() || line[0] == '#') continue;
      const std::vector<std::string> f = split_tabs(line);
      if (!header) {
        if (f.size() != 4 || f[0] != "game_num" || f[1] != "set" || f[3] != "usable") {
          throw std::runtime_error(split_tsv + ": not the split's header: '" + line + "'");
        }
        header = true;
        continue;
      }
      if (f.size() != 4) throw std::runtime_error(split_tsv + ": not a row of the split: '" + line + "'");
      const int n = whole(f[0], split_tsv);
      if (f[1] == "start") {
        sources.start_set.insert(n);
        ++sources.listed_start;
        if (f[3] == "usable") {
          ++sources.listed_usable;
          usable.push_back(n);
        }
      } else if (f[1] == "heldout") {
        sources.held_out.insert(n);
      } else {
        throw std::runtime_error(split_tsv + ": a set that is neither start nor heldout: '" + line + "'");
      }
    }
    if (!header) throw std::runtime_error(split_tsv + ": no header");
  }
  // The games played on another set-up.
  std::set<int> other;
  {
    std::istringstream in(file_text(variants_tsv));
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.empty() || line[0] == '#') continue;
      const std::vector<std::string> f = split_tabs(line);
      if (f.size() != 2) throw std::runtime_error(variants_tsv + ": not a row: '" + line + "'");
      other.insert(whole(f[0], variants_tsv));
    }
  }
  std::sort(usable.begin(), usable.end());
  for (const int n : usable) {
    if (other.count(n) != 0) {
      ++sources.other_setup;
      continue;
    }
    const std::filesystem::path file = std::filesystem::path(records_dir) / (record_name(n) + ".5dpgn");
    if (!std::filesystem::is_regular_file(file)) {
      ++sources.absent;
      continue;
    }
    t5d::PgnRecord rec = t5d::read_pgn(file_text(file));
    if (rec.unreadable || rec.headers_unreadable) {
      ++sources.not_replayed;
      continue;
    }
    try {
      t5d::PgnReplay game(std::move(rec));
      if (game.game() != "Standard - Turn Zero") {
        ++sources.other_setup;
        continue;
      }
      RecordGame rg{n, record_name(n), game.state(), {}};
      while (!game.finished()) {
        GameState s = game.state();
        std::vector<Move> moves;
        for (const t5d::PgnMove& written : game.record().actions[game.actions_played()].moves) {
          const Move m = game.resolve(s, written);
          s.apply(m);
          moves.push_back(m);
        }
        game.play_next();
        rg.turns.push_back(std::move(moves));
      }
      if (rg.turns.empty()) {
        ++sources.not_replayed;
        continue;
      }
      sources.records.push_back(std::move(rg));
    } catch (const std::exception&) {
      ++sources.not_replayed;
    }
  }
}

// ==== C. A game ======================================================================

const char* end_name(EndKind k) noexcept {
  switch (k) {
    case EndKind::CapTurns: return "cap turns";
    case EndKind::CapBoards: return "cap boards";
    case EndKind::Mate: return "mate";
    case EndKind::Stalemate: return "stalemate";
    case EndKind::Undecided: return "undecided";
    case EndKind::Fault: return "fault";
  }
  return "?";
}

bool end_meets_nm16(EndKind k) noexcept {
  return k == EndKind::CapTurns || k == EndKind::CapBoards || k == EndKind::Mate || k == EndKind::Stalemate;
}

const char* refusal_name(std::size_t r) noexcept {
  switch (r) {
    case kRefusedAtCap: return "at the cap";
    case kRefusedMated: return "mated at the start";
    case kRefusedStalemated: return "stalemated at the start";
    default: return "?";
  }
}

std::size_t stack_of(int active_timelines) noexcept {
  if (active_timelines <= 1) return 0;
  if (active_timelines == 2) return 1;
  if (active_timelines <= 4) return 2;
  if (active_timelines <= 8) return 3;
  return 4;
}

const char* stack_name(std::size_t s) noexcept {
  static constexpr const char* kNames[kStacks] = {"1", "2", "3-4", "5-8", "9+"};
  return s < kStacks ? kNames[s] : "?";
}

const char* generator_stop_name(GeneratorStop s) noexcept {
  switch (s) {
    case GeneratorStop::Unknown: return "unknown";
    case GeneratorStop::Nodes: return "nodes";
    case GeneratorStop::Positions: return "positions";
    case GeneratorStop::Memory: return "memory";
    case GeneratorStop::Failed: return "failed";
    case GeneratorStop::Unfit: return "unfit";
  }
  return "?";
}

GeneratorStop root_generator_stop(const SearchCounters& c) noexcept {
  // One node entered: the counters are the root's alone, and it built one generator at most.
  if (c.nodes != 1) return GeneratorStop::Unknown;
  if (c.generators_failed != 0) return GeneratorStop::Failed;
  if (c.layouts_unfit != 0) return GeneratorStop::Unfit;
  if (c.generators_stopped_by_memory != 0) return GeneratorStop::Memory;
  if (c.generators_stopped_by_positions != 0) return GeneratorStop::Positions;
  if (c.generators_stopped_by_nodes != 0) return GeneratorStop::Nodes;
  return GeneratorStop::Unknown;
}

std::optional<std::string> play_checked(GameState& state, const std::vector<Move>& turn, bool& unchecked) {
  unchecked = false;
  if (turn.empty()) return std::string("the turn has no move");
  try {
    t5d::MoveList list;
    for (std::size_t i = 0; i < turn.size(); ++i) {
      const Move& m = turn[i];
      if (!state.may_move()) return "move " + std::to_string(i + 1) + " (" + write_move(m) + "): no move may be made now";
      list.clear();
      t5d::generate_moves(state, list);
      if (std::find(list.begin(), list.end(), m) == list.end()) {
        return "move " + std::to_string(i + 1) + " (" + write_move(m) + ") is not a move of the state as it stands";
      }
      state.apply(m);
    }
    const t5d::SubmitStatus status = state.submission_status(t5d::standard_check_ruling());
    if (status == t5d::SubmitStatus::ObligationsUnmet) return std::string("the turn leaves the mover's obligations unmet");
    if (status == t5d::SubmitStatus::Unsafe) return std::string("the turn leaves a royal piece capturable (rulebook C4)");
    if (status == t5d::SubmitStatus::Unchecked) unchecked = true;
    state.submit(t5d::standard_check_ruling());
  } catch (const std::exception& e) {
    return std::string("the rules engine refused it: ") + e.what();
  }
  return std::nullopt;
}

namespace {

// `text` on one line, as a line of data must be whatever an exception's text holds.
std::string one_line(std::string text) {
  for (char& c : text) {
    if (c == '\n' || c == '\r') c = ' ';
  }
  return text;
}

}  // namespace

Recheck recheck_position(const GameState& position, std::uint64_t detector_nodes, const RecheckSeams& seams) {
  Recheck out;
  // A turn found: its text, and its replay on a copy.
  const auto found = [&out, &position](const std::vector<Move>& turn, const std::string& by) {
    GameState copy = position;
    bool unchecked = false;
    if (auto e = play_checked(copy, turn, unchecked)) {
      out.answer = RecheckAnswer::Failed;
      out.text = "failed: the turn found by " + by + " is illegal (" + *e + "): " + write_turn(turn);
      out.fault = "the recheck's turn (" + write_turn(turn) + "), found by " + by + ", is illegal: " + *e;
      return;
    }
    out.answer = RecheckAnswer::TurnExists;
    out.text = "a turn exists, found by " + by + ": " + write_turn(turn);
  };
  const auto none = [&out](bool in_check, const std::string& by) {
    out.answer = RecheckAnswer::None;
    out.text = std::string("none, proven, ") + (in_check ? "in check" : "not in check") + ", by " + by;
  };
  try {
    // 1. The turn finder.
    t5d::MoveList scratch;
    t5d::SearchBudget finder_budget = t5d::SearchBudget::nodes(kRecheckFinderNodes + t5d::count_moves(position, scratch));
    finder_budget.max_stored = kRecheckFinderStored;
    FoundTurn f = find_turn(position, nullptr, finder_budget, scratch);
    if (seams.finder) seams.finder(f);
    // The step that answered, or all four when none did, with what they cost.
    const std::string moves = std::to_string(f.tried) + " single moves";
    const std::string dead_ends = std::to_string(f.conflicts + f.played) + " dead ends";
    const std::string nodes = std::to_string(f.nodes) + " nodes";
    const std::string finder = "the turn finder (" +
                               (f.step == FinderStep::OneMove   ? "one move, after " + moves
                                : f.step == FinderStep::Clauses ? "its clause search, " + dead_ends + " after " + moves
                                : f.step == FinderStep::Timelines
                                    ? "new timelines one after another, " + nodes + " and " + dead_ends + " after " + moves
                                : f.step == FinderStep::Generator ? "its generator, " + nodes + " after " + moves + " and " + dead_ends
                                                                  : "its four steps, " + nodes + " and " + dead_ends + " after " + moves) +
                               ")";
    if (f.turn) {
      found(*f.turn, finder);
      return out;
    }
    if (f.none) {
      none(t5d::in_check(position), finder);
      return out;
    }
    // 2. The detector.
    const t5d::SearchBudget budget = t5d::SearchBudget::nodes(detector_nodes);
    t5d::MateResult mr = t5d::detect_mate(position, t5d::Detector::Hypercuboid, budget);
    if (seams.detector) seams.detector(mr);
    const std::string detector = "the detector (" + std::to_string(mr.stats.nodes) + " nodes)";
    if (mr.verdict == t5d::Outcome::Ongoing) {
      found(mr.witness, detector);
    } else if (mr.verdict == t5d::Outcome::Checkmate || mr.verdict == t5d::Outcome::Stalemate) {
      none(mr.in_check, detector);
    } else {
      out.answer = RecheckAnswer::Stopped;
      const bool memory = budget_stop(mr.stats, budget) == BudgetStop::Memory;
      out.text = std::string("stopped too, by ") + (memory ? "the memory ceiling" : "its budget of nodes") + ": " + detector;
    }
    out.text += "; " + finder + (f.failed ? " threw" : " found none");
  } catch (const std::exception& e) {
    out = Recheck{RecheckAnswer::Failed, "failed: " + one_line(e.what()), {}};
  }
  return out;
}

std::vector<std::vector<Move>> first_turns(const GameState& state, const Net& net, const SearchOptions& options, std::size_t most) {
  std::vector<std::vector<Move>> out;
  const OrderingValues ordering = ordering_values(net);
  const OptionScorer scorer(state, ordering, ScoreRole::Root);
  if (!scorer.fits()) return out;
  t5d::MoveList scratch;
  t5d::SearchBudget budget = t5d::SearchBudget::nodes(options.generator_nodes + t5d::count_moves(state, scratch));
  budget.max_stored = options.generator_stored;
  t5d::TurnGenerator gen(state, scorer, t5d::TurnUnit::Successors, budget);
  while (out.size() < most) {
    std::optional<t5d::GeneratedTurn> t = gen.next();
    if (!t) break;
    out.push_back(std::move(t->moves));
  }
  return out;
}

int count_boards(const GameState& state) noexcept {
  const t5d::Multiverse& mv = state.multiverse();
  int boards = 0;
  for (int p = mv.min_timeline(); p <= mv.max_timeline(); ++p) {
    const t5d::Timeline* t = mv.timeline(p);
    if (t != nullptr) boards += t->length();
  }
  return boards;
}

int count_timelines(const GameState& state) noexcept { return state.multiverse().timeline_count(); }

int count_active(const GameState& state) noexcept {
  return state.multiverse().timeline_count() - static_cast<int>(state.inactive_timelines().size());
}

Player::Player(const Settings& settings, const Sources& sources, Seams seams, Progress progress)
    : settings_(settings),
      sources_(sources),
      seams_(std::move(seams)),
      progress_(std::move(progress)),
      engine_(std::make_unique<Engine>(seams_.engine)) {
  if (auto e = engine_->set_option("Threads", "1")) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_option("Hash", std::to_string(settings_.hash_mib))) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_option("EvalFile", settings_.eval_file)) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_root_detector_retries(settings_.retries)) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_turn_finder(settings_.turn_finder)) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_quiescence_generator_nodes(settings_.quiescence_generator_nodes)) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->prepare()) throw std::runtime_error("selfplay: " + *e);
  if (sources_.setups.size() != static_cast<std::size_t>(kSetUps)) throw std::runtime_error("selfplay: the sixteen set-ups are not loaded");
}

Player::~Player() = default;

std::uint64_t fnv1a(std::string_view bytes) noexcept {
  std::uint64_t h = kFnvOffset;
  for (const char c : bytes) h = (h ^ static_cast<unsigned char>(c)) * kFnvPrime;
  return h;
}

std::uint64_t bootstrap_net_hash(const Net& net) {
  const std::vector<std::uint8_t> bytes = write_net_file(net, kGen1KindsMask, bootstrap_provenance());
  std::uint64_t h = kFnvOffset;
  for (const std::uint8_t b : bytes) h = (h ^ b) * kFnvPrime;
  return h;
}

std::uint64_t Player::net_hash() const {
  if (!net_hash_) net_hash_ = settings_.eval_file.empty() ? bootstrap_net_hash(engine_->net()) : fnv1a(file_text(settings_.eval_file));
  return *net_hash_;
}

std::string Player::net_identity() const {
  const std::string h = std::to_string(net_hash());
  if (settings_.eval_file.empty()) {
    return "bootstrap (spec 8.1), FNV-1a 64 " + h + " of its gen-1 net file as `fractal-net bootstrap` writes it";
  }
  return settings_.eval_file + ", FNV-1a 64 " + h + " of the file";
}

std::int64_t Player::now_ms() const {
  if (seams_.clock_ms) return seams_.clock_ms();
  const std::chrono::steady_clock::duration since = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
}

StartDraw draw_start(std::uint64_t game, Draws& draws, const Sources& sources, const Settings& settings, const Net& net,
                     const SearchOptions& options) {
  const SourceKind kind = source_kind(game);
  if (kind == SourceKind::Record) {
    if (sources.records.empty()) throw std::runtime_error("selfplay: game " + std::to_string(game) + " needs the t0database records (--records)");
    const auto index = static_cast<std::size_t>(draws.below(sources.records.size()));
    const RecordGame& rg = sources.records[index];
    StartDraw st(rg.start);
    st.kind = kind;
    st.record = index;
    st.record_number = rg.number;
    const std::uint64_t at = draws.below(rg.turns.size());  // its final position excluded
    for (std::uint64_t k = 0; k < at; ++k) {
      bool unchecked = false;
      if (auto e = play_checked(st.state, rg.turns[static_cast<std::size_t>(k)], unchecked)) {
        throw std::runtime_error("selfplay: " + rg.name + " turn " + std::to_string(k) + " does not replay: " + *e);
      }
    }
    st.start_turns = static_cast<int>(at);
    st.source = rg.name + " turn " + std::to_string(at);
    st.nodes = jittered_nodes(settings.nodes, draws.below(kJitterDraws));
    return st;
  }
  const auto setup = static_cast<std::size_t>(game % static_cast<std::uint64_t>(kSetUps));
  StartDraw st(sources.setups[setup].turn_start);
  st.kind = kind;
  st.setup = static_cast<int>(setup);
  st.source = "set-up " + sources.setup_names[setup];
  if (st.kind == SourceKind::Plain) {
    st.nodes = settings.nodes;
    return st;
  }
  st.nodes = jittered_nodes(settings.nodes, draws.below(kJitterDraws));
  st.opening_wanted = kOpeningLeast + draws.below(kOpeningMost - kOpeningLeast + 1);
  for (std::uint64_t i = 0; i < st.opening_wanted; ++i) {
    const std::vector<std::vector<Move>> turns = first_turns(st.state, net, options, kOpeningPool);
    if (turns.empty()) {
      st.opening_short = true;
      break;
    }
    const std::vector<Move>& turn = turns[static_cast<std::size_t>(draws.below(turns.size()))];
    GameState next = st.state;
    bool unchecked = false;
    if (auto e = play_checked(next, turn, unchecked)) {
      st.fault = "opening turn " + std::to_string(i + 1) + " (" + write_turn(turn) + ") is illegal: " + *e;
      break;
    }
    st.state = std::move(next);
    st.opening.push_back(turn);
  }
  st.start_turns = static_cast<int>(st.opening.size());
  return st;
}

namespace {

// How a detector's answer other than Unknown contradicts the engine's verdict: nothing when it agrees.
std::optional<std::string> contradiction(const t5d::MateResult& mr, bool mated, const char* who) {
  const std::string said = std::string("the engine said ") + (mated ? "mated" : "stalemated") + ", and " + who;
  if (mr.verdict == t5d::Outcome::Ongoing) return said + " found a legal turn (" + write_turn(mr.witness) + ")";
  if ((mr.verdict == t5d::Outcome::Checkmate) != mated) return said + " proved " + (mated ? "stalemate" : "checkmate");
  return std::nullopt;
}

// The failures one search's counters hold, by name, or nothing (header comment, "The search's own
// counters").
std::string counted_failures(const SearchCounters& c) {
  const std::array<std::pair<const char*, std::uint64_t>, 4> counted = {{{"generators_failed", c.generators_failed},
                                                                         {"witnesses_rejected", c.witnesses_rejected},
                                                                         {"hints_unmatched", c.hints_unmatched},
                                                                         {"finder_failed", c.finder_failed}}};
  std::string out;
  for (const auto& [name, n] : counted) {
    if (n != 0) out += std::string(out.empty() ? "" : ", ") + name + " " + std::to_string(n);
  }
  return out;
}

// A turn start for people: T, B and the timelines.
std::string turn_start_text(int turns, const GameState& state) {
  return "T " + std::to_string(turns) + ", boards " + std::to_string(count_boards(state)) + ", timelines " +
         std::to_string(count_timelines(state));
}

// A game's fault text (header comment, "A fault and a fault text"): every fault in the order
// found; past four, the first three, how many more, and the last.
std::string fault_text(const std::vector<std::string>& faults) {
  constexpr std::size_t kAll = 4;
  std::string out;
  for (std::size_t i = 0; i < faults.size(); ++i) {
    if (!out.empty()) out += "; ";
    if (faults.size() > kAll && i == kAll - 1) {
      out += "(" + std::to_string(faults.size() - kAll) + " more); ";
      i = faults.size() - 1;
    }
    out += faults[i];
  }
  return out;
}

}  // namespace

std::optional<std::string> Player::cross_check(const GameState& state, bool mated, std::uint64_t game, GameSummary& g) {
  t5d::MateResult mr = t5d::detect_mate(state, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(settings_.cross_check_nodes));
  if (seams_.cross_check) seams_.cross_check(game, mr);
  if (mr.stats.stopped_by_memory) ++g.memory_stops->checks;
  if (mr.verdict == t5d::Outcome::Unknown) {
    ++g.cross_check_undecided;
    return std::nullopt;
  }
  return contradiction(mr, mated, "the detector");
}

std::optional<std::string> Player::second_check(const GameState& state, bool mated, std::uint64_t game, GameSummary& g) {
  if (!g.second_check) return std::nullopt;
  t5d::SearchBudget budget = t5d::SearchBudget::nodes(settings_.second_check_nodes);
  budget.max_stored = kSecondCheckStored;
  t5d::MateResult mr = t5d::detect_mate(state, t5d::Detector::Naive, budget);
  if (seams_.second_check) seams_.second_check(game, mr);
  if (mr.stats.stopped_by_memory) ++g.memory_stops->checks;
  if (mr.verdict == t5d::Outcome::Unknown) {
    ++g.second_check->undecided;
    return std::nullopt;
  }
  std::optional<std::string> c = contradiction(mr, mated, "the naive detector");
  if (!c) ++g.second_check->agreed;
  return c;
}

EndRecord Player::ask(const GameState& state, std::uint64_t nodes, std::uint64_t game) {
  if (auto e = engine_->set_position(GamePosition{PositionStart{}, {}, state, {}, {}, state, state})) {
    throw std::runtime_error("selfplay: " + *e);
  }
  GoLimits limits;
  limits.nodes = nodes;
  EndRecord out;
  bool came = false;
  EngineSink sink;
  sink.end = [&out, &came](const EndRecord& r) {
    out = r;
    came = true;
  };
  if (auto e = engine_->go(limits, std::move(sink))) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->wait()) throw std::runtime_error("selfplay: " + *e);
  if (!came) throw std::runtime_error("selfplay: the engine delivered no end record");
  if (seams_.end_record) seams_.end_record(game, out);
  return out;
}

namespace {

// What one search did, for the tables (header comment, "The tables"): counted for every search
// of the game that ran (an end record neither MidTurn nor Failed).
void note_search(GameSummary& g, const EndRecord& rec) {
  if (rec.kind == fractal::EndKind::MidTurn || rec.kind == fractal::EndKind::Failed) return;
  ++g.searches;
  g.depths.push_back(rec.depth);
  // Whether the turn finder answered the root (header comment, "What an undecided root and a forced
  // turn say"): its turn was searched; or it proved there is none, which ends the search in a verdict
  // at the root, the only node such a search enters.
  const bool verdict = rec.kind == fractal::EndKind::Mated || rec.kind == fractal::EndKind::Stalemated;
  const bool by_finder = rec.counters.finder_root_turns > 0 || (verdict && rec.counters.finder_proofs > 0);
  if (by_finder) ++*g.finder;
  if (rec.root_detector.roots == 0) return;
  ++g.roots_asked;
  if (rec.root_detector.roots_again > 0) ++g.roots_again;
  if (by_finder) return;
  // A search whose root ran out of retries ends NoTurn with its last root search stopped; in
  // every other search each root search that asked was answered, after at most calls_most calls
  // (header comment, "The tables").
  const bool ran_out =
      rec.kind == fractal::EndKind::NoTurn && rec.root_detector.last_asked && rec.root_detector.last_stop != BudgetStop::None;
  g.answered_at.push_back(ran_out ? std::uint64_t{0} : rec.root_detector.calls_most);
}

}  // namespace

GameSummary Player::play(std::uint64_t game) {
  try {
    return play_game(game);
  } catch (const std::exception& e) {
    // An error of the run, the game named once.
    const std::string what = e.what();
    const std::string name = "game " + std::to_string(game);
    const std::size_t at = what.find(name);
    const std::size_t after = at + name.size();
    if (at != std::string::npos && (after == what.size() || what[after] < '0' || what[after] > '9')) throw;
    throw std::runtime_error("selfplay: " + name + ": " + what);
  } catch (...) {
    throw std::runtime_error("selfplay: game " + std::to_string(game) + ": something that is no exception of the standard library was thrown");
  }
}

GameSummary Player::play_game(std::uint64_t game) {
  if (game >= kGames) throw std::runtime_error("selfplay: no game " + std::to_string(game));
  Draws draws(game_seed(settings_.seed, game));
  GameSummary g;
  g.game = game;
  g.kind = source_kind(game);
  g.forced = 0;
  g.finder = 0;
  if (settings_.second_check_nodes > 0) g.second_check.emplace();
  g.memory_stops.emplace();
  // The game's faults in the order found, those that leave its end alone among them.
  std::vector<std::string> faults;
  // One search, its counters read (header comment, "The search's own counters").
  const auto search = [this, game, &g, &faults](const GameState& state, std::uint64_t nodes, const std::string& where) {
    EndRecord r = ask(state, nodes, game);
    if (const std::string failed = counted_failures(r.counters); !failed.empty()) {
      faults.push_back(where + "the search counted a failure of its own: " + failed);
    }
    g.memory_stops->generators += r.counters.generators_stopped_by_memory + r.counters.finder_stopped_by_memory;
    g.memory_stops->detectors += r.counters.detector_stopped_by_memory;
    return r;
  };
  int refusals = 0;
  std::optional<StartDraw> drawn;
  EndRecord first;
  std::int64_t started = 0;
  bool faulted = false;
  // A line of progress (header comment, "Progress"), with the seconds since the start was drawn.
  const auto say = [this, game, &started](const std::string& what) {
    if (progress_) progress_("game " + std::to_string(game) + what + ", " + seconds_text(now_ms() - started) + " s");
  };
  // A verdict at a start that the cross-check contradicts: the game is a FAULT, kept as this
  // game and never drawn again (header comment, "A start refused").
  std::string start_fault;
  while (true) {
    drawn.emplace(draw_start(game, draws, sources_, settings_, engine_->net(), engine_->search_options()));
    StartDraw& st = *drawn;
    // Never a held-out game (spec 9.4): checked at every draw, whatever loaded the records.
    if (st.kind == SourceKind::Record &&
        (sources_.held_out.count(st.record_number) != 0 || sources_.start_set.count(st.record_number) == 0)) {
      throw std::runtime_error("selfplay: game " + std::to_string(game) + " drew " + st.source + ", which is not a start game");
    }
    started = now_ms();
    say(" starts: " + st.source + ", N " + std::to_string(st.nodes) + ", " + turn_start_text(st.start_turns, st.state));
    if (!st.fault.empty()) {
      faulted = true;
      break;
    }
    if (auto e = engine_->new_game()) throw std::runtime_error("selfplay: " + *e);
    std::size_t refused = kRefusalReasons;
    if (st.start_turns >= settings_.cap_turns || count_boards(st.state) >= settings_.cap_boards) {
      refused = kRefusedAtCap;
    } else {
      const std::string at_start = "game " + std::to_string(game) + " at its start (" + st.source + "): ";
      first = search(st.state, st.nodes,
                     "game " + std::to_string(game) + " at turn " + std::to_string(st.start_turns) + ", its start (" + st.source + "): ");
      if (first.kind == fractal::EndKind::Mated || first.kind == fractal::EndKind::Stalemated) {
        const bool mated = first.kind == fractal::EndKind::Mated;
        say(" at its start: the cross-check begins");
        const std::optional<std::string> c = cross_check(st.state, mated, game, g);
        if (g.second_check) say(" at its start: the second check begins");
        if (auto second = second_check(st.state, mated, game, g)) faults.push_back(at_start + *second);
        if (c) {
          start_fault = at_start + *c;
          break;
        }
        refused = mated ? kRefusedMated : kRefusedStalemated;
      }
    }
    if (refused == kRefusalReasons) break;
    if (st.kind == SourceKind::Plain) {
      throw std::runtime_error("selfplay: game " + std::to_string(game) + " (" + st.source + ") is refused: " + refusal_name(refused));
    }
    say(std::string("'s start is refused: ") + refusal_name(refused));
    ++g.refused[refused];
    if (++refusals > kMostRefusals) {
      throw std::runtime_error("selfplay: game " + std::to_string(game) + ": " + std::to_string(refusals) + " starts refused");
    }
  }
  StartDraw& st = *drawn;
  g.setup = st.setup;
  g.nodes = st.nodes;
  g.opening_wanted = st.opening_wanted;
  g.opening_played = st.opening.size();
  g.opening_short = st.opening_short;
  g.start_turns = st.start_turns;

  GameState state = st.state;
  int turns = st.start_turns;
  std::vector<std::vector<Move>> played;
  bool over = false;
  // The game ends in a FAULT.
  const auto end_fault = [&g, &faults, &over](std::string why) {
    g.end = EndKind::Fault;
    faults.push_back(std::move(why));
    over = true;
  };
  if (faulted) {
    end_fault(st.fault);
  } else if (!start_fault.empty()) {
    // The start's search ran: it is counted, and the game ends there.
    note_search(g, first);
    end_fault(start_fault);
  }
  EndRecord rec = first;
  while (!over) {
    note_search(g, rec);
    const std::string where = "game " + std::to_string(game) + " at turn " + std::to_string(turns) + ": ";
    switch (rec.kind) {
      case fractal::EndKind::Turn: {
        std::vector<Move> turn = rec.turn ? *rec.turn : std::vector<Move>{};
        if (seams_.engine_turn) seams_.engine_turn(game, turn);
        const int before = count_timelines(state);
        const std::size_t stack = stack_of(count_active(state));
        GameState next = state;
        bool unchecked = false;
        if (auto e = play_checked(next, turn, unchecked)) {
          end_fault(where + "the engine's turn (" + write_turn(turn) + ") is illegal: " + *e);
          break;
        }
        if (seams_.submission) seams_.submission(game, unchecked);
        if (unchecked) ++g.unchecked_submissions;
        ++g.stack_turns[stack];
        if (count_timelines(next) > before) ++g.stack_created[stack];
        // Forced: its root's generator had yielded nothing (header comment, "What an undecided root
        // and a forced turn say").
        if (rec.root_detector.roots > 0 || rec.counters.finder_root_turns > 0) ++*g.forced;
        state = std::move(next);
        ++turns;
        ++g.engine_turns;
        played.push_back(std::move(turn));
        say(": " + turn_start_text(turns, state));
        break;
      }
      case fractal::EndKind::Mated:
      case fractal::EndKind::Stalemated: {
        const bool mated = rec.kind == fractal::EndKind::Mated;
        g.end = mated ? EndKind::Mate : EndKind::Stalemate;
        over = true;
        say(" at T " + std::to_string(turns) + ": the cross-check begins");
        const std::optional<std::string> c = cross_check(state, mated, game, g);
        if (g.second_check) say(" at T " + std::to_string(turns) + ": the second check begins");
        if (auto second = second_check(state, mated, game, g)) faults.push_back(where + *second);
        if (c) end_fault(where + *c);
        break;
      }
      case fractal::EndKind::NoTurn: {
        const RootDetectorRecord& rd = rec.root_detector;
        const auto calls = static_cast<std::uint64_t>(settings_.retries) + 1;
        const bool by_budget = (rd.last_stop == BudgetStop::Nodes || rd.last_stop == BudgetStop::Positions) && rd.last_calls == calls;
        const bool by_memory = rd.last_stop == BudgetStop::Memory;
        if (!rec.stopped && rd.last_asked && (by_budget || by_memory)) {
          g.end = EndKind::Undecided;
          g.root_stop = RootStop{rd.last_stop, rd.last_calls, root_generator_stop(rec.counters)};
          if (settings_.recheck) {
            RecheckSeams seams;
            if (seams_.recheck_finder) seams.finder = [this, game](FoundTurn& f) { seams_.recheck_finder(game, f); };
            if (seams_.recheck_detector) seams.detector = [this, game](t5d::MateResult& m) { seams_.recheck_detector(game, m); };
            say(" at T " + std::to_string(turns) + ": the recheck begins");
            const Recheck again = recheck_position(state, settings_.recheck_nodes, seams);
            g.recheck = again.text;
            if (!again.fault.empty()) faults.push_back(where + again.fault);
          }
          over = true;
        } else {
          end_fault(where + "no turn found and none proven, but not because the root's detector was stopped by its budget on its "
                            "last call (stopped " +
                    (rec.stopped ? std::string("yes") : std::string("no")) + ", last root asked " +
                    (rd.last_asked ? std::string("yes") : std::string("no")) + ", calls " + std::to_string(rd.last_calls) +
                    ", stopped by " + budget_stop_name(rd.last_stop) + ")");
        }
        break;
      }
      case fractal::EndKind::MidTurn:
      case fractal::EndKind::Failed:
        end_fault(where + "the engine answered " + end_kind_name(rec.kind) + ": " + rec.reason);
        break;
    }
    if (over) break;
    // The cap, at the turn start, before the engine is asked.
    if (turns >= settings_.cap_turns) {
      g.end = EndKind::CapTurns;
      break;
    }
    if (count_boards(state) >= settings_.cap_boards) {
      g.end = EndKind::CapBoards;
      break;
    }
    rec = search(state, st.nodes, "game " + std::to_string(game) + " at turn " + std::to_string(turns) + ": ");
  }
  g.turns = turns;
  g.boards = count_boards(state);
  g.timelines = count_timelines(state);
  g.fault = one_line(fault_text(faults));
  g.milliseconds = now_ms() - started;
  g.record = record_text(game, st.nodes, st.source, st.opening, played, g.end);
  say(std::string(" ends: ") + end_name(g.end));
  return g;
}

// ==== D. Records, checksums, lines and tables =========================================

std::uint64_t checksum(const std::vector<GameSummary>& games, bool slice_only) {
  std::uint64_t h = kFnvOffset;
  for (const GameSummary& g : games) {
    if (slice_only && !in_slice(g.game)) continue;
    for (const char c : g.record) h = (h ^ static_cast<unsigned char>(c)) * kFnvPrime;
    h = (h ^ static_cast<unsigned char>('\n')) * kFnvPrime;
  }
  return h;
}

std::string record_text(std::uint64_t game, std::uint64_t nodes, const std::string& source, const std::vector<std::vector<Move>>& opening,
                        const std::vector<std::vector<Move>>& turns, EndKind end) {
  return "game " + std::to_string(game) + " nodes " + std::to_string(nodes) + " | source " + source + " | opening " + write_line(opening) +
         " | turns " + write_line(turns) + " | end " + end_name(end);
}

std::string_view game_text(const std::string& record) noexcept {
  const std::size_t at = record.find("| source ");
  if (at == std::string::npos) return record;
  return std::string_view(record).substr(at);
}

namespace {

// Lines of data: "data" then space-separated fields key=value; a value of free text is written
// "#<bytes>:<text>"; the record is the last field and runs to the end of the line.
void put(std::string& s, const char* key, const std::string& value) {
  s += ' ';
  s += key;
  s += '=';
  s += value;
}

void put_text(std::string& s, const char* key, const std::string& text) { put(s, key, "#" + std::to_string(text.size()) + ":" + text); }

template <class T>
std::string csv(const T& values) {
  std::string out;
  for (const auto& v : values) {
    if (!out.empty()) out += ',';
    out += std::to_string(v);
  }
  return out.empty() ? std::string("-") : out;
}

std::uint64_t read_u64(std::string_view text, const std::string& line) {
  if (text.empty() || text.size() > 19) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
  std::uint64_t v = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
    v = v * 10 + static_cast<std::uint64_t>(c - '0');
  }
  return v;
}

std::int64_t read_i64(std::string_view text, const std::string& line) {
  if (!text.empty() && text[0] == '-') return -static_cast<std::int64_t>(read_u64(text.substr(1), line));
  return static_cast<std::int64_t>(read_u64(text, line));
}

int read_int(std::string_view text, const std::string& line) { return static_cast<int>(read_i64(text, line)); }

std::vector<std::uint64_t> read_csv(std::string_view text, const std::string& line) {
  std::vector<std::uint64_t> out;
  if (text == "-") return out;
  std::size_t at = 0;
  while (true) {
    const std::size_t comma = text.find(',', at);
    out.push_back(read_u64(text.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at), line));
    if (comma == std::string_view::npos) break;
    at = comma + 1;
  }
  return out;
}

// What stopped a root's detector, as a line of data writes it: one word each.
const char* detector_stop_word(BudgetStop s) noexcept {
  switch (s) {
    case BudgetStop::None: return "none";
    case BudgetStop::Nodes: return "nodes";
    case BudgetStop::Positions: return "positions";
    case BudgetStop::Memory: return "memory";
  }
  return "?";
}

RootStop read_root_stop(std::string_view text, const std::string& line) {
  std::array<std::string, 3> words;
  std::istringstream in{std::string(text)};
  for (std::string& w : words) std::getline(in, w, ',');
  RootStop r;
  r.calls = read_u64(words[1], line);
  bool detector = false;
  for (const BudgetStop s : {BudgetStop::None, BudgetStop::Nodes, BudgetStop::Positions, BudgetStop::Memory}) {
    if (words[0] != detector_stop_word(s)) continue;
    r.detector = s;
    detector = true;
  }
  bool generator = false;
  for (const GeneratorStop s : {GeneratorStop::Unknown, GeneratorStop::Nodes, GeneratorStop::Positions, GeneratorStop::Memory,
                                GeneratorStop::Failed, GeneratorStop::Unfit}) {
    if (words[2] != generator_stop_name(s)) continue;
    r.generator = s;
    generator = true;
  }
  if (!detector || !generator || !in.eof()) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
  return r;
}

// The fields a line of data may lack, being written before them (header comment, "What was added
// later, and older files"); and how many it must hold.
bool optional_field(const std::string& key) {
  return key == "forced" || key == "finder" || key == "root_stop" || key == "second_check" || key == "memory_stops";
}
constexpr std::size_t kFieldsRequired = 23;

// The record against the fields it repeats: it starts "game <game> nodes <nodes> " and ends
// "| end <end's name>" (play() writes it so). Throws, naming the game and both values, when one
// differs.
void hold_record(const GameSummary& g, const std::string& line) {
  const auto differ = [&g, &line](const char* what, const std::string& in_record, const std::string& in_field) {
    throw std::runtime_error("selfplay: game " + std::to_string(g.game) + ": its record disagrees with its line of data: " + what + " '" +
                             in_record + "' in the record, '" + in_field + "' in the field: " + line);
  };
  const std::string& rec = g.record;
  // The record's first four words, read by a string stream: "game", its game, "nodes", its nodes.
  std::array<std::string, 4> words;
  std::istringstream head(rec.substr(0, rec.find(" |")));
  for (std::string& w : words) head >> w;
  if (words[0] != "game") differ("its first word", words[0], "game");
  if (words[1] != std::to_string(g.game)) differ("game", words[1], std::to_string(g.game));
  if (words[2] != "nodes") differ("its third word", words[2], "nodes");
  if (words[3] != std::to_string(g.nodes)) differ("nodes", words[3], std::to_string(g.nodes));
  const std::string start = "game " + std::to_string(g.game) + " nodes " + std::to_string(g.nodes) + " | ";
  if (!rec.starts_with(start)) differ("its start", rec.substr(0, std::min(rec.size(), rec.find(" |"))), start);
  // Exactly one end marker, and what follows it the line's end (a second marker, or none, is a
  // record play() never writes).
  const std::size_t end_at = rec.find("| end ");
  std::size_t markers = 0;
  for (std::size_t at = end_at; at != std::string::npos; at = rec.find("| end ", at + 1)) ++markers;
  if (markers != 1) {
    throw std::runtime_error("selfplay: game " + std::to_string(g.game) + ": its record holds " + std::to_string(markers) +
                             " end markers ('| end '), not exactly one: " + line);
  }
  const std::string end = rec.substr(end_at + 6);
  if (end != end_name(g.end)) differ("end", end, end_name(g.end));
}

}  // namespace

std::string data_line(const GameSummary& g) {
  std::string s = "data";
  put(s, "game", std::to_string(g.game));
  put(s, "kind", std::to_string(static_cast<int>(g.kind)));
  put(s, "setup", std::to_string(g.setup));
  put(s, "nodes", std::to_string(g.nodes));
  put(s, "opening", std::to_string(g.opening_wanted) + "," + std::to_string(g.opening_played) + "," + (g.opening_short ? "1" : "0"));
  put(s, "engine_turns", std::to_string(g.engine_turns));
  put(s, "turns", std::to_string(g.start_turns) + "," + std::to_string(g.turns));
  put(s, "boards", std::to_string(g.boards));
  put(s, "timelines", std::to_string(g.timelines));
  put(s, "end", std::to_string(static_cast<int>(g.end)));
  put(s, "depths", csv(g.depths));
  put(s, "searches", std::to_string(g.searches));
  put(s, "roots", std::to_string(g.roots_asked) + "," + std::to_string(g.roots_again));
  put(s, "answered", csv(g.answered_at));
  put(s, "refused", csv(g.refused));
  put(s, "stack_turns", csv(g.stack_turns));
  put(s, "stack_created", csv(g.stack_created));
  put(s, "cross_check_undecided", std::to_string(g.cross_check_undecided));
  put(s, "unchecked", std::to_string(g.unchecked_submissions));
  put(s, "ms", std::to_string(g.milliseconds));
  put_text(s, "recheck", g.recheck);
  put_text(s, "fault", g.fault);
  if (g.forced) put(s, "forced", std::to_string(*g.forced));
  if (g.finder) put(s, "finder", std::to_string(*g.finder));
  if (g.root_stop) {
    put(s, "root_stop", std::string(detector_stop_word(g.root_stop->detector)) + "," + std::to_string(g.root_stop->calls) + "," +
                            generator_stop_name(g.root_stop->generator));
  }
  if (g.second_check) put(s, "second_check", std::to_string(g.second_check->agreed) + "," + std::to_string(g.second_check->undecided));
  if (g.memory_stops) {
    put(s, "memory_stops", std::to_string(g.memory_stops->generators) + "," + std::to_string(g.memory_stops->detectors) + "," +
                               std::to_string(g.memory_stops->checks));
  }
  s += " record=" + g.record;
  return s;
}

std::optional<GameSummary> parse_data(std::string_view text) {
  if (!text.starts_with("data ")) return std::nullopt;
  const std::string line(text);
  GameSummary g;
  std::size_t at = 5;
  std::set<std::string> seen;
  std::size_t required = 0;
  while (at < text.size()) {
    const std::size_t eq = text.find('=', at);
    if (eq == std::string_view::npos) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
    const std::string key(text.substr(at, eq - at));
    if (!seen.insert(key).second) throw std::runtime_error("selfplay: a field twice in a line of data: " + line);
    if (!optional_field(key)) ++required;
    std::size_t vbegin = eq + 1;
    if (key == "record") {
      g.record = std::string(text.substr(vbegin));
      at = text.size();
      break;
    }
    std::string_view value;
    if (vbegin < text.size() && text[vbegin] == '#') {
      const std::size_t colon = text.find(':', vbegin);
      if (colon == std::string_view::npos) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
      const std::uint64_t n = read_u64(text.substr(vbegin + 1, colon - vbegin - 1), line);
      if (colon + 1 + n > text.size()) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
      value = text.substr(colon + 1, static_cast<std::size_t>(n));
      at = colon + 1 + static_cast<std::size_t>(n);
    } else {
      const std::size_t space = text.find(' ', vbegin);
      value = text.substr(vbegin, space == std::string_view::npos ? std::string_view::npos : space - vbegin);
      at = space == std::string_view::npos ? text.size() : space;
    }
    if (at < text.size()) {
      if (text[at] != ' ') throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
      ++at;
    }
    const std::vector<std::uint64_t> list = (key == "depths" || key == "answered" || key == "refused" || key == "stack_turns" ||
                                             key == "stack_created" || key == "opening" || key == "turns" || key == "roots" ||
                                             key == "second_check" || key == "memory_stops")
                                                ? read_csv(value, line)
                                                : std::vector<std::uint64_t>{};
    const auto want = [&](std::size_t n) {
      if (list.size() != n) throw std::runtime_error("selfplay: a field of the wrong length in a line of data: " + line);
    };
    if (key == "game") {
      g.game = read_u64(value, line);
    } else if (key == "kind") {
      const int k = read_int(value, line);
      if (k < 0 || k > 2) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
      g.kind = static_cast<SourceKind>(k);
    } else if (key == "setup") {
      g.setup = read_int(value, line);
    } else if (key == "nodes") {
      g.nodes = read_u64(value, line);
    } else if (key == "opening") {
      want(3);
      g.opening_wanted = list[0];
      g.opening_played = list[1];
      g.opening_short = list[2] != 0;
    } else if (key == "engine_turns") {
      g.engine_turns = read_u64(value, line);
    } else if (key == "turns") {
      want(2);
      g.start_turns = static_cast<int>(list[0]);
      g.turns = static_cast<int>(list[1]);
    } else if (key == "boards") {
      g.boards = read_int(value, line);
    } else if (key == "timelines") {
      g.timelines = read_int(value, line);
    } else if (key == "end") {
      const int k = read_int(value, line);
      if (k < 0 || k > 5) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
      g.end = static_cast<EndKind>(k);
    } else if (key == "depths") {
      for (const std::uint64_t d : list) g.depths.push_back(static_cast<int>(d));
    } else if (key == "searches") {
      g.searches = read_u64(value, line);
    } else if (key == "roots") {
      want(2);
      g.roots_asked = list[0];
      g.roots_again = list[1];
    } else if (key == "answered") {
      g.answered_at = list;
    } else if (key == "refused") {
      want(kRefusalReasons);
      std::copy(list.begin(), list.end(), g.refused.begin());
    } else if (key == "stack_turns") {
      want(kStacks);
      std::copy(list.begin(), list.end(), g.stack_turns.begin());
    } else if (key == "stack_created") {
      want(kStacks);
      std::copy(list.begin(), list.end(), g.stack_created.begin());
    } else if (key == "cross_check_undecided") {
      g.cross_check_undecided = read_u64(value, line);
    } else if (key == "unchecked") {
      g.unchecked_submissions = read_u64(value, line);
    } else if (key == "ms") {
      g.milliseconds = read_i64(value, line);
    } else if (key == "recheck") {
      g.recheck = std::string(value);
    } else if (key == "fault") {
      g.fault = std::string(value);
    } else if (key == "forced") {
      g.forced = read_u64(value, line);
    } else if (key == "finder") {
      g.finder = read_u64(value, line);
    } else if (key == "root_stop") {
      g.root_stop = read_root_stop(value, line);
    } else if (key == "second_check") {
      want(2);
      g.second_check = SecondCheck{list[0], list[1]};
    } else if (key == "memory_stops") {
      want(3);
      g.memory_stops = MemoryStops{list[0], list[1], list[2]};
    } else {
      throw std::runtime_error("selfplay: an unknown field in a line of data: " + line);
    }
  }
  if (seen.count("record") == 0 || required != kFieldsRequired) {
    throw std::runtime_error("selfplay: a line of data with fields missing: " + line);
  }
  hold_record(g, line);
  return g;
}

bool can_replay(const GameSummary& g, const Sources& sources) noexcept {
  return source_kind(g.game) != SourceKind::Record || !sources.records.empty();
}

namespace {

// The turns of a record's line of turns, each played on `state` through the state machine as it is
// read; `after` is called with the state before and after each. `what` names the line in an error.
std::vector<std::vector<Move>> replay_line(GameState& state, const std::string& text, const std::string& what,
                                           const std::function<void(const GameState& before, const GameState& next)>& after) {
  std::vector<std::vector<Move>> turns;
  std::vector<Move> turn;
  GameState mid = state;
  std::istringstream in(text);
  for (std::string token; in >> token;) {
    const std::string where = what + " " + std::to_string(turns.size() + 1);
    if (token != kSubmitWord) {
      const ReadResult<Move> m = read_move(mid, token);
      if (!m.ok()) throw std::runtime_error(where + ": " + m.error);
      mid.apply(*m.value);
      turn.push_back(*m.value);
      continue;
    }
    GameState next = state;
    bool unchecked = false;
    if (auto e = play_checked(next, turn, unchecked)) throw std::runtime_error(where + " (" + write_turn(turn) + ") is illegal: " + *e);
    if (after) after(state, next);
    state = std::move(next);
    mid = state;
    turns.push_back(std::move(turn));
    turn.clear();
  }
  if (!turn.empty()) {
    throw std::runtime_error(what + " " + std::to_string(turns.size() + 1) + " (" + write_turn(turn) + ") is not submitted");
  }
  return turns;
}

// The start a record names, for the game's number: the set-up's, or the record game's at the turn
// written ("t0db-NNNN turn K"), its K turns played.
Replay replay_start(const GameSummary& g, const std::string& source, const Sources& sources) {
  if (source_kind(g.game) != SourceKind::Record) {
    const auto setup = static_cast<std::size_t>(g.game % static_cast<std::uint64_t>(kSetUps));
    const std::string want = "set-up " + sources.setup_names.at(setup);
    if (source != want) throw std::runtime_error("its source is '" + source + "', and its number gives it '" + want + "'");
    return Replay(sources.setups.at(setup).turn_start);
  }
  if (sources.records.empty()) throw std::runtime_error("it starts from a t0database record, and none is loaded");
  const std::size_t space = source.find(" turn ");
  for (const RecordGame& rg : sources.records) {
    if (space == std::string::npos || source.substr(0, space) != rg.name) continue;
    for (std::size_t k = 0; k < rg.turns.size(); ++k) {  // the final position is no start
      if (source.substr(space + 6) != std::to_string(k)) continue;
      Replay r(rg.start);
      for (std::size_t i = 0; i < k; ++i) {
        bool unchecked = false;
        if (auto e = play_checked(r.last, rg.turns[i], unchecked)) {
          throw std::runtime_error(rg.name + " turn " + std::to_string(i) + " does not replay: " + *e);
        }
      }
      r.start_turns = static_cast<int>(k);
      return r;
    }
  }
  throw std::runtime_error("its source is '" + source + "', no turn start of the record games loaded");
}

}  // namespace

Replay replay_record(const GameSummary& g, const Sources& sources) {
  // The record's five parts, by the marks between them (record_text).
  const std::array<std::string, 4> marks = {" | source ", " | opening ", " | turns ", " | end "};
  std::array<std::string, 4> parts;
  std::size_t from = 0;
  for (std::size_t i = 0; i < marks.size(); ++i) {
    const std::size_t at = g.record.find(marks[i], from);
    if (at == std::string::npos) throw std::runtime_error("its record holds no '" + marks[i] + "'");
    if (i > 0) parts[i - 1] = g.record.substr(from, at - from);
    from = at + marks[i].size();
  }
  Replay r = replay_start(g, parts[0], sources);
  r.opening = replay_line(r.last, parts[1], "opening turn", {});
  r.start_turns += static_cast<int>(r.opening.size());
  r.boards.push_back(count_boards(r.last));
  r.turns = replay_line(r.last, parts[2], "engine turn", [&r](const GameState& before, const GameState& next) {
    const std::size_t stack = stack_of(count_active(before));
    ++r.stack_turns[stack];
    if (count_timelines(next) > count_timelines(before)) ++r.stack_created[stack];
    r.boards.push_back(count_boards(next));
  });
  r.timelines = count_timelines(r.last);
  const std::string text = record_text(g.game, g.nodes, parts[0], r.opening, r.turns, g.end);
  if (text != g.record) throw std::runtime_error("its record is not written as a run writes the game it replays to: '" + text + "'");
  return r;
}

std::optional<std::string> hold_replay(const GameSummary& g, const Replay& r, int cap_turns, int cap_boards) {
  const auto differs = [](const char* what, const std::string& line, const std::string& replay) {
    return "its line of data says " + std::string(what) + " " + line + ", and its record replays to " + replay;
  };
  const std::size_t engine_turns = r.turns.size();
  const int turns = r.start_turns + static_cast<int>(engine_turns);
  const int boards = r.boards.back();
  const auto number = [](auto v) { return std::to_string(v); };
  if (g.opening_played != r.opening.size()) return differs("opening turns played", number(g.opening_played), number(r.opening.size()));
  if (g.start_turns != r.start_turns) return differs("T at its start", number(g.start_turns), number(r.start_turns));
  if (g.engine_turns != engine_turns) return differs("engine turns", number(g.engine_turns), number(engine_turns));
  if (g.turns != turns) return differs("T at its end", number(g.turns), number(turns));
  if (g.boards != boards) return differs("boards", number(g.boards), number(boards));
  if (g.timelines != r.timelines) return differs("timelines", number(g.timelines), number(r.timelines));
  if (g.stack_turns != r.stack_turns) return differs("turns by stack", csv(g.stack_turns), csv(r.stack_turns));
  if (g.stack_created != r.stack_created) return differs("turns creating a timeline by stack", csv(g.stack_created), csv(r.stack_created));
  if (g.forced.value_or(0) > g.engine_turns) {
    return "its line of data says " + number(*g.forced) + " of its " + number(g.engine_turns) + " engine turns were forced";
  }
  // The caps, tested at every turn start before the engine was asked: turns first when both hold.
  const bool capped = g.end == EndKind::CapTurns || g.end == EndKind::CapBoards;
  for (std::size_t i = 0; i < r.boards.size(); ++i) {
    const bool last = i + 1 == r.boards.size();
    if (last && g.end == EndKind::Fault) break;  // a start that faulted was not tested
    const int t = r.start_turns + static_cast<int>(i);
    const std::string there =
        "T " + number(t) + " and B " + number(r.boards[i]) + ", the caps " + number(cap_turns) + " and " + number(cap_boards);
    const bool by_turns = t >= cap_turns;
    const bool by_boards = r.boards[i] >= cap_boards;
    if (!last || !capped) {
      if (by_turns || by_boards) return "it goes on past a turn start at the cap (" + there + ")";
    } else if (g.end == EndKind::CapTurns ? !by_turns : (by_turns || !by_boards)) {
      return "its end is '" + std::string(end_name(g.end)) + "', and its record ends at " + there;
    }
  }
  if (capped && engine_turns == 0) return std::string("it ends at the cap at its start, where a run refuses the start");
  if ((g.end == EndKind::Mate || g.end == EndKind::Stalemate) && t5d::in_check(r.last) != (g.end == EndKind::Mate)) {
    return "its end is '" + std::string(end_name(g.end)) + "', and the side to move at its record's end is " +
           (g.end == EndKind::Mate ? "not in check" : "in check");
  }
  return std::nullopt;
}

std::string seconds_text(std::int64_t ms) {
  std::string frac = std::to_string(ms % 1000);
  while (frac.size() < 3) frac.insert(frac.begin(), '0');
  return std::to_string(ms / 1000) + "." + frac;
}

std::string game_line(const GameSummary& g, const std::vector<std::string>& setup_names) {
  std::string source;
  const std::size_t s = g.record.find("| source ");
  const std::size_t e = g.record.find(" | opening");
  if (s != std::string::npos && e != std::string::npos && e > s + 9) source = g.record.substr(s + 9, e - s - 9);
  (void)setup_names;
  std::vector<int> d = g.depths;
  std::sort(d.begin(), d.end());
  const int median = d.empty() ? 0 : d[(d.size() - 1) / 2];
  std::string end = end_name(g.end);
  if (!g.recheck.empty()) end += " (recheck: " + g.recheck + ")";
  if (!g.fault.empty()) end += " (" + g.fault + ")";
  char buf[512];
  std::snprintf(buf, sizeof buf, "game %3llu | %-40s | N %3llu | opening %llu/%llu%s | engine turns %3llu | T %3d B %3d timelines %3d | depth %d | "
                "roots asked %llu again %llu | %lld.%03lld s | ",
                static_cast<unsigned long long>(g.game), source.c_str(), static_cast<unsigned long long>(g.nodes),
                static_cast<unsigned long long>(g.opening_played), static_cast<unsigned long long>(g.opening_wanted),
                g.opening_short ? " (generator yielded none)" : "", static_cast<unsigned long long>(g.engine_turns), g.turns, g.boards,
                g.timelines, median, static_cast<unsigned long long>(g.roots_asked), static_cast<unsigned long long>(g.roots_again),
                static_cast<long long>(g.milliseconds / 1000), static_cast<long long>(g.milliseconds % 1000));
  return std::string(buf) + end;
}

namespace {

int lower_median(std::vector<int> v) {
  if (v.empty()) return 0;
  std::sort(v.begin(), v.end());
  return v[(v.size() - 1) / 2];
}

int most(const std::vector<int>& v) { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); }

std::string share(std::uint64_t part, std::uint64_t whole) {
  if (whole == 0) return "-";
  return std::to_string(part) + "/" + std::to_string(whole) + " " + std::to_string(part * 100 / whole) + "%";
}

struct Group {
  std::string name;
  std::vector<const GameSummary*> games;
};

std::vector<Group> groups(const std::vector<GameSummary>& games, const std::vector<std::string>& setup_names) {
  std::vector<Group> out;
  for (std::size_t s = 0; s < setup_names.size(); ++s) {
    Group grp{setup_names[s], {}};
    for (const GameSummary& g : games) {
      if (g.setup == static_cast<int>(s)) grp.games.push_back(&g);
    }
    out.push_back(std::move(grp));
  }
  Group rec{"t0database starts", {}};
  for (const GameSummary& g : games) {
    if (g.setup < 0) rec.games.push_back(&g);
  }
  out.push_back(std::move(rec));
  for (const SourceKind k : {SourceKind::Plain, SourceKind::Opening, SourceKind::Record}) {
    Group grp{std::string("source: ") + source_kind_name(k), {}};
    for (const GameSummary& g : games) {
      if (g.kind == k) grp.games.push_back(&g);
    }
    out.push_back(std::move(grp));
  }
  Group all{"all", {}};
  for (const GameSummary& g : games) all.games.push_back(&g);
  out.push_back(std::move(all));
  return out;
}

// A row of cells: the first left-aligned in `first` columns, the rest right-aligned in `width`.
std::string row(const std::vector<std::string>& cells, std::size_t first, std::size_t width) {
  std::string out;
  for (std::size_t i = 0; i < cells.size(); ++i) {
    const std::string& c = cells[i];
    const std::size_t w = i == 0 ? first : width;
    if (i == 0) {
      out += c;
      if (c.size() < w) out.append(w - c.size(), ' ');
    } else {
      out += ' ';
      if (c.size() < w) out.append(w - c.size(), ' ');
      out += c;
    }
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out + "\n";
}

std::string u(std::uint64_t v) { return std::to_string(v); }

}  // namespace

std::string tables(const std::vector<GameSummary>& games, const std::vector<std::string>& setup_names, int retries) {
  const std::vector<Group> gs = groups(games, setup_names);
  std::string out;
  const std::size_t first = 40;

  out += "\ntable 1: games, ends by kind (the cap by arm), starts refused by reason, distinct games\n";
  out += row({"group", "games", "mate", "stalemate", "cap-turns", "cap-boards", "undecided", "fault", "ref-cap", "ref-mated", "ref-stale",
              "distinct"},
             first, 10);
  for (const Group& grp : gs) {
    std::array<std::uint64_t, 6> ends{};
    std::array<std::uint64_t, kRefusalReasons> refused{};
    std::set<std::string_view> distinct;
    for (const GameSummary* g : grp.games) {
      ++ends[static_cast<std::size_t>(g->end)];
      for (std::size_t r = 0; r < kRefusalReasons; ++r) refused[r] += g->refused[r];
      distinct.insert(game_text(g->record));
    }
    out += row({grp.name, u(grp.games.size()), u(ends[2]), u(ends[3]), u(ends[0]), u(ends[1]), u(ends[4]), u(ends[5]), u(refused[0]),
                u(refused[1]), u(refused[2]), u(distinct.size())},
               first, 10);
  }

  out += "\ntable 2: at the end, T (turns from the game's own start), B (boards) and timelines, median and most; completed depth "
         "of a search, median\n";
  out += row({"group", "T-med", "T-most", "B-med", "B-most", "tl-med", "tl-most", "searches", "depth-med"}, first, 9);
  for (const Group& grp : gs) {
    std::vector<int> t;
    std::vector<int> b;
    std::vector<int> tl;
    std::vector<int> depth;
    std::uint64_t searches = 0;
    for (const GameSummary* g : grp.games) {
      t.push_back(g->turns);
      b.push_back(g->boards);
      tl.push_back(g->timelines);
      depth.insert(depth.end(), g->depths.begin(), g->depths.end());
      searches += g->searches;
    }
    out += row({grp.name, std::to_string(lower_median(t)), std::to_string(most(t)), std::to_string(lower_median(b)), std::to_string(most(b)),
                std::to_string(lower_median(tl)), std::to_string(most(tl)), u(searches), std::to_string(lower_median(depth))},
               first, 9);
  }

  out += "\ntable 3: searches whose root asked its detector, asked it again, and the call at which it answered (never: its retries "
         "ran out); verdicts the cross-check left undecided\n";
  std::vector<std::string> head = {"group", "searches", "asked", "again"};
  const auto calls = static_cast<std::size_t>(retries) + 1;
  for (std::size_t c = 1; c <= calls; ++c) head.push_back("call-" + std::to_string(c));
  head.push_back("never");
  head.push_back("x-undecided");
  out += row(head, first, 11);
  for (const Group& grp : gs) {
    std::uint64_t searches = 0;
    std::uint64_t asked = 0;
    std::uint64_t again = 0;
    std::uint64_t undecided = 0;
    std::vector<std::uint64_t> at(calls + 1, 0);
    std::uint64_t beyond = 0;
    for (const GameSummary* g : grp.games) {
      searches += g->searches;
      asked += g->roots_asked;
      again += g->roots_again;
      undecided += g->cross_check_undecided;
      for (const std::uint64_t a : g->answered_at) {
        if (a <= calls) {
          ++at[static_cast<std::size_t>(a)];
        } else {
          ++beyond;
        }
      }
    }
    std::vector<std::string> cells = {grp.name, u(searches), u(asked), u(again)};
    for (std::size_t c = 1; c <= calls; ++c) cells.push_back(u(at[c]));
    cells.push_back(u(at[0]));
    cells.push_back(u(undecided));
    if (beyond != 0) cells.push_back("(" + u(beyond) + " past the retries)");
    out += row(cells, first, 11);
  }

  out += "\ntable 4: the engine's turns that create a timeline, by the active timelines at the turn's start (spec 8's stacks): "
         "created/turns and a whole percent\n";
  std::vector<std::string> head4 = {"group"};
  for (std::size_t s = 0; s < kStacks; ++s) head4.push_back(std::string("stack ") + stack_name(s));
  out += row(head4, first, 18);
  for (const Group& grp : gs) {
    std::array<std::uint64_t, kStacks> turns{};
    std::array<std::uint64_t, kStacks> created{};
    for (const GameSummary* g : grp.games) {
      for (std::size_t s = 0; s < kStacks; ++s) {
        turns[s] += g->stack_turns[s];
        created[s] += g->stack_created[s];
      }
    }
    std::vector<std::string> cells = {grp.name};
    for (std::size_t s = 0; s < kStacks; ++s) cells.push_back(share(created[s], turns[s]));
    out += row(cells, first, 18);
  }

  out += "\ntable 5: of the games whose lines say it (said): the engine's turns that were forced (the one turn its root had), "
         "forced/turns and a whole percent; roots the turn finder answered; undecided ends by what stopped the root's detector; "
         "verdicts the second check agreed with and left undecided; the memory ceiling's stops of generators, detector calls and the "
         "tool's checks\n";
  out += row({"group", "said", "forced", "finder", "by-nodes", "by-held", "by-memory", "2nd-agreed", "2nd-undec", "mem-gen", "mem-det",
              "mem-check"},
             first, 11);
  for (const Group& grp : gs) {
    std::uint64_t said = 0;
    std::uint64_t forced = 0;
    std::uint64_t turns = 0;
    std::uint64_t finder = 0;
    std::array<std::uint64_t, 4> stops{};  // by BudgetStop
    std::optional<SecondCheck> second;
    MemoryStops memory;
    for (const GameSummary* g : grp.games) {
      if (g->second_check) {
        if (!second) second.emplace();
        second->agreed += g->second_check->agreed;
        second->undecided += g->second_check->undecided;
      }
      if (!g->forced) continue;
      ++said;
      forced += *g->forced;
      turns += g->engine_turns;
      finder += g->finder.value_or(0);
      if (g->root_stop) ++stops[static_cast<std::size_t>(g->root_stop->detector)];
      const MemoryStops m = g->memory_stops.value_or(MemoryStops{});
      memory.generators += m.generators;
      memory.detectors += m.detectors;
      memory.checks += m.checks;
    }
    const auto cell = [said](std::uint64_t v) { return said == 0 ? std::string("-") : u(v); };
    out += row({grp.name, u(said), share(forced, turns), cell(finder), cell(stops[static_cast<std::size_t>(BudgetStop::Nodes)]),
                cell(stops[static_cast<std::size_t>(BudgetStop::Positions)]), cell(stops[static_cast<std::size_t>(BudgetStop::Memory)]),
                second ? u(second->agreed) : std::string("-"), second ? u(second->undecided) : std::string("-"), cell(memory.generators),
                cell(memory.detectors), cell(memory.checks)},
               first, 11);
  }
  return out;
}

std::string check_lines(const std::vector<GameSummary>& games) {
  SecondCheck second;
  std::uint64_t checked = 0;
  MemoryStops memory;
  std::uint64_t counted = 0;
  for (const GameSummary& g : games) {
    if (g.second_check) {
      ++checked;
      second.agreed += g.second_check->agreed;
      second.undecided += g.second_check->undecided;
    }
    if (g.memory_stops) {
      ++counted;
      memory.generators += g.memory_stops->generators;
      memory.detectors += g.memory_stops->detectors;
      memory.checks += g.memory_stops->checks;
    }
  }
  const auto of = [&games](std::uint64_t n) { return " (the lines of " + u(n) + " of " + u(games.size()) + " games say)\n"; };
  return "second check: " + u(second.agreed) + " verdicts agreed by the naive detector, " + u(second.undecided) + " left undecided" +
         of(checked) + "memory ceiling: " + u(memory.generators) + " generators, " + u(memory.detectors) + " detector calls and " +
         u(memory.checks) + " checks of a verdict stopped by it" + of(counted);
}

std::string checksum_lines(const std::vector<GameSummary>& games) {
  std::string out = "checksum " + std::to_string(checksum(games, false)) + " over " + std::to_string(games.size()) + " games";
  if (!games.empty()) out += " (" + std::to_string(games.front().game) + " to " + std::to_string(games.back().game) + ")";
  out += "\n";
  std::size_t slice = 0;
  for (const GameSummary& g : games) {
    if (in_slice(g.game)) ++slice;
  }
  if (slice == kGames / kSliceEvery) {
    out += "slice checksum " + std::to_string(checksum(games, true)) + " over " + std::to_string(slice) + " games (every 25th)\n";
  } else {
    out += "slice checksum not printed: " + std::to_string(slice) + " of the slice's 40 games were played\n";
  }
  return out;
}

int exit_status(const std::vector<GameSummary>& games) noexcept {
  for (const GameSummary& g : games) {
    if (!end_meets_nm16(g.end) || !g.fault.empty()) return 1;
  }
  return 0;
}

std::vector<GameSummary> in_game_order(std::vector<GameSummary> games) {
  std::sort(games.begin(), games.end(), [](const GameSummary& a, const GameSummary& b) { return a.game < b.game; });
  for (std::size_t i = 1; i < games.size(); ++i) {
    if (games[i].game == games[i - 1].game) throw std::runtime_error("selfplay: game " + std::to_string(games[i].game) + " appears twice");
  }
  return games;
}

}  // namespace fractal::selfplay

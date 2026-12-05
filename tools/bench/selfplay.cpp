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

Player::Player(const Settings& settings, const Sources& sources, Seams seams)
    : settings_(settings), sources_(sources), seams_(std::move(seams)), engine_(std::make_unique<Engine>(seams_.engine)) {
  if (auto e = engine_->set_option("Threads", "1")) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_option("Hash", std::to_string(settings_.hash_mib))) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_option("EvalFile", settings_.eval_file)) throw std::runtime_error("selfplay: " + *e);
  if (auto e = engine_->set_root_detector_retries(settings_.retries)) throw std::runtime_error("selfplay: " + *e);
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
  if (settings_.eval_file.empty()) return bootstrap_net_hash(engine_->net());
  return fnv1a(file_text(settings_.eval_file));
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
    bool unchecked = false;
    if (auto e = play_checked(st.state, turn, unchecked)) {
      st.fault = "opening turn " + std::to_string(i + 1) + " (" + write_turn(turn) + ") is illegal: " + *e;
      break;
    }
    st.opening.push_back(turn);
  }
  st.start_turns = static_cast<int>(st.opening.size());
  return st;
}

std::optional<std::string> Player::cross_check(const GameState& state, bool mated, std::uint64_t game, GameSummary& g) {
  t5d::MateResult mr = t5d::detect_mate(state, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(settings_.cross_check_nodes));
  if (seams_.cross_check) seams_.cross_check(game, mr);
  const std::string said = std::string("the engine said ") + (mated ? "mated" : "stalemated");
  if (mr.verdict == t5d::Outcome::Unknown) {
    ++g.cross_check_undecided;
    return std::nullopt;
  }
  if (mr.verdict == t5d::Outcome::Ongoing) return said + ", and the detector found a legal turn (" + write_turn(mr.witness) + ")";
  if ((mr.verdict == t5d::Outcome::Checkmate) != mated) return said + ", and the detector proved " + (mated ? "stalemate" : "checkmate");
  return std::nullopt;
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
  if (rec.root_detector.roots == 0) return;
  ++g.roots_asked;
  if (rec.root_detector.roots_again > 0) ++g.roots_again;
  // A search whose root ran out of retries ends NoTurn with its last root search stopped; in
  // every other search each root search that asked was answered, after at most calls_most calls
  // (header comment, "The tables").
  const bool ran_out =
      rec.kind == fractal::EndKind::NoTurn && rec.root_detector.last_asked && rec.root_detector.last_stop != BudgetStop::None;
  g.answered_at.push_back(ran_out ? std::uint64_t{0} : rec.root_detector.calls_most);
}

}  // namespace

GameSummary Player::play(std::uint64_t game) {
  if (game >= kGames) throw std::runtime_error("selfplay: no game " + std::to_string(game));
  Draws draws(game_seed(settings_.seed, game));
  GameSummary g;
  g.game = game;
  g.kind = source_kind(game);
  int refusals = 0;
  std::optional<StartDraw> drawn;
  EndRecord first;
  std::int64_t started = 0;
  bool faulted = false;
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
    if (!st.fault.empty()) {
      faulted = true;
      break;
    }
    if (auto e = engine_->new_game()) throw std::runtime_error("selfplay: " + *e);
    std::size_t refused = kRefusalReasons;
    if (st.start_turns >= settings_.cap_turns || count_boards(st.state) >= settings_.cap_boards) {
      refused = kRefusedAtCap;
    } else {
      first = ask(st.state, st.nodes, game);
      if (first.kind == fractal::EndKind::Mated || first.kind == fractal::EndKind::Stalemated) {
        const bool mated = first.kind == fractal::EndKind::Mated;
        if (auto c = cross_check(st.state, mated, game, g)) {
          start_fault = "game " + std::to_string(game) + " at its start (" + st.source + "): " + *c;
          break;
        }
        refused = mated ? kRefusedMated : kRefusedStalemated;
      }
    }
    if (refused == kRefusalReasons) break;
    if (st.kind == SourceKind::Plain) {
      throw std::runtime_error("selfplay: game " + std::to_string(game) + " (" + st.source + ") is refused: " + refusal_name(refused));
    }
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
  if (faulted) {
    g.end = EndKind::Fault;
    g.fault = st.fault;
    over = true;
  } else if (!start_fault.empty()) {
    // The start's search ran: it is counted, and the game ends there.
    note_search(g, first);
    g.end = EndKind::Fault;
    g.fault = start_fault;
    over = true;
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
          g.end = EndKind::Fault;
          g.fault = where + "the engine's turn (" + write_turn(turn) + ") is illegal: " + *e;
          over = true;
          break;
        }
        if (seams_.submission) seams_.submission(game, unchecked);
        if (unchecked) ++g.unchecked_submissions;
        ++g.stack_turns[stack];
        if (count_timelines(next) > before) ++g.stack_created[stack];
        state = std::move(next);
        ++turns;
        ++g.engine_turns;
        played.push_back(std::move(turn));
        break;
      }
      case fractal::EndKind::Mated:
      case fractal::EndKind::Stalemated: {
        const bool mated = rec.kind == fractal::EndKind::Mated;
        g.end = mated ? EndKind::Mate : EndKind::Stalemate;
        if (auto c = cross_check(state, mated, game, g)) {
          g.end = EndKind::Fault;
          g.fault = where + *c;
        }
        over = true;
        break;
      }
      case fractal::EndKind::NoTurn: {
        const RootDetectorRecord& rd = rec.root_detector;
        const auto calls = static_cast<std::uint64_t>(settings_.retries) + 1;
        const bool by_budget = (rd.last_stop == BudgetStop::Nodes || rd.last_stop == BudgetStop::Positions) && rd.last_calls == calls;
        const bool by_memory = rd.last_stop == BudgetStop::Memory;
        if (!rec.stopped && rd.last_asked && (by_budget || by_memory)) {
          g.end = EndKind::Undecided;
          if (settings_.recheck) {
            const t5d::MateResult mr =
                t5d::detect_mate(state, t5d::Detector::Hypercuboid, t5d::SearchBudget::nodes(settings_.recheck_nodes));
            if (mr.verdict == t5d::Outcome::Ongoing) {
              g.recheck = "a turn exists";
            } else if (mr.verdict == t5d::Outcome::Checkmate || mr.verdict == t5d::Outcome::Stalemate) {
              g.recheck = std::string("none, proven, ") + (mr.in_check ? "in check" : "not in check");
            } else {
              g.recheck = std::string("stopped too, by ") + (mr.stats.stopped_by_memory ? "the memory ceiling" : "its budget");
            }
          }
        } else {
          g.end = EndKind::Fault;
          g.fault = where + "no turn found and none proven, but not because the root's detector was stopped by its budget on its "
                            "last call (stopped " +
                    (rec.stopped ? std::string("yes") : std::string("no")) + ", last root asked " +
                    (rd.last_asked ? std::string("yes") : std::string("no")) + ", calls " + std::to_string(rd.last_calls) +
                    ", stopped by " + budget_stop_name(rd.last_stop) + ")";
        }
        over = true;
        break;
      }
      case fractal::EndKind::MidTurn:
      case fractal::EndKind::Failed:
        g.end = EndKind::Fault;
        g.fault = where + "the engine answered " + end_kind_name(rec.kind) + ": " + rec.reason;
        over = true;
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
    rec = ask(state, st.nodes, game);
  }
  g.turns = turns;
  g.boards = count_boards(state);
  g.timelines = count_timelines(state);
  g.milliseconds = now_ms() - started;
  g.record = "game " + std::to_string(game) + " nodes " + std::to_string(st.nodes) + " | source " + st.source + " | opening " +
             write_line(st.opening) + " | turns " + write_line(played) + " | end " + end_name(g.end);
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
  s += " record=" + g.record;
  return s;
}

std::optional<GameSummary> parse_data(std::string_view text) {
  if (!text.starts_with("data ")) return std::nullopt;
  const std::string line(text);
  GameSummary g;
  std::size_t at = 5;
  std::set<std::string> seen;
  while (at < text.size()) {
    const std::size_t eq = text.find('=', at);
    if (eq == std::string_view::npos) throw std::runtime_error("selfplay: a line of data cannot be read: " + line);
    const std::string key(text.substr(at, eq - at));
    if (!seen.insert(key).second) throw std::runtime_error("selfplay: a field twice in a line of data: " + line);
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
                                             key == "stack_created" || key == "opening" || key == "turns" || key == "roots")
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
    } else {
      throw std::runtime_error("selfplay: an unknown field in a line of data: " + line);
    }
  }
  if (seen.count("record") == 0 || seen.size() != 23) throw std::runtime_error("selfplay: a line of data with fields missing: " + line);
  hold_record(g, line);
  return g;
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
  return out;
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

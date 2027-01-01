// Fractal - src/engine.cpp
//
// The engine object, Lazy SMP and the memory setting (include/fractal/engine.hpp; docs/SPEC.md
// 6, NA7 and NA8; 11, NE2 and NE4; 3.3 items 1 and 6).
//
// New code written for Fractal, from the spec's text and the session's design brief. It drives
// the search through its public interface only, implements no rule, and reads no clock where
// the header comment says none is read.

#include "fractal/engine.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "fractal/net_file.hpp"
#include "t5d/pool.hpp"
#include "t5d/search.hpp"
#include "t5d/state.hpp"
#include "t5d/types.hpp"

namespace fractal {

namespace {

GamePosition startpos() {
  ReadResult<GamePosition> r = parse_position("startpos");
  if (!r.ok()) throw std::logic_error("engine: startpos could not be read: " + r.error);
  return std::move(*r.value);
}

bool same_name(std::string_view a, std::string_view b) noexcept {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return true;
}

// A whole decimal integer, an optional sign and digits only, within lo .. hi; else why not.
std::optional<std::string> read_spin(std::string_view name, std::string_view text, std::int64_t lo, std::int64_t hi,
                                     std::int64_t& out) {
  std::size_t i = 0;
  bool negative = false;
  if (i < text.size() && (text[i] == '+' || text[i] == '-')) negative = text[i++] == '-';
  if (i == text.size()) return std::string(name) + ": '" + std::string(text) + "' is not an integer";
  std::int64_t v = 0;
  for (; i < text.size(); ++i) {
    const char c = text[i];
    if (c < '0' || c > '9') return std::string(name) + ": '" + std::string(text) + "' is not an integer";
    // Anything past hi (at most 2^20 here) is out of range: stop before it could overflow.
    if (v > hi) break;
    v = v * 10 + (c - '0');
  }
  if (negative) v = -v;
  if (i < text.size() || v < lo || v > hi) {
    return std::string(name) + ": " + std::string(text) + " is out of range " + std::to_string(lo) + " .. " + std::to_string(hi);
  }
  out = v;
  return std::nullopt;
}

int active_timelines(const t5d::GameState& s) {
  return s.multiverse().timeline_count() - static_cast<int>(s.inactive_timelines().size());
}

}  // namespace

const char* end_kind_name(EndKind k) noexcept {
  switch (k) {
    case EndKind::Turn: return "turn";
    case EndKind::Mated: return "mated";
    case EndKind::Stalemated: return "stalemated";
    case EndKind::NoTurn: return "no turn";
    case EndKind::MidTurn: return "mid-turn";
    case EndKind::Failed: return "failed";
  }
  return "?";
}

// ==== The memory ====================================================================

MemoryDivision divide_memory(std::int64_t hash_mib, int threads) noexcept {
  MemoryDivision d;
  const auto h = static_cast<std::uint64_t>(clamp_to(hash_mib, 1, kHashMaxMiB));
  const auto t = static_cast<std::uint64_t>(clamp_to(threads, kThreadsMin, kThreadsMax));
  d.threads = static_cast<int>(t);
  d.hash_bytes = h * kMiB;  // at most 2^36
  // The cache: H / 8 over the threads, in entries, within its range a thread.
  d.cache_entries = std::clamp<std::uint64_t>(d.hash_bytes / kCacheShareDivisor / t / kEvalEntryReserve, kCacheEntriesMin,
                                              kCacheEntriesMax);
  d.cache_bytes = t * d.cache_entries * kEvalEntryReserve;  // at most 2^8 x 2^16 x 2^11
  d.pool_bytes = t * kHandlePoolReserve;
  d.spare_bytes = t * kSpareTablesReserve;
  const std::uint64_t entry = TranspositionTable::entry_bytes();
  const std::uint64_t least = (kLeastTableBytes + entry - 1) / entry;
  const std::uint64_t reserved = d.reserved();
  const std::uint64_t room = d.hash_bytes > reserved ? (d.hash_bytes - reserved) / entry : 0;
  d.table_entries = std::max(room, least);
  d.table_bytes = d.table_entries * entry;
  d.fits = d.total() <= d.hash_bytes;
  return d;
}

// ==== One go ========================================================================

void note_root_search(RootDetectorRecord& record, bool asked, std::uint64_t calls, BudgetStop stop) noexcept {
  record.last_asked = asked;
  record.last_calls = calls;
  record.last_stop = asked ? stop : BudgetStop::None;
  if (asked) {
    ++record.roots;
    if (calls > 1) ++record.roots_again;
    record.calls_most = std::max(record.calls_most, calls);
  }
}

namespace {

// The main thread's root searches (header comment, "The root's detector in the end record"):
// the root's state, the calls made on it since the last root report, and the record.
struct RootWatch {
  const t5d::GameState* root = nullptr;
  std::uint64_t calls = 0;
  RootDetectorRecord record;
};

}  // namespace

struct Engine::Run {
  GoLimits limits;
  EngineSink sink;
  int threads = 1;
  int depth = 1;  // go() sets it
  bool waits_for_stop = false;
  std::optional<std::string> failure;  // prepare() failed
  bool mid_turn = false;
  // The clock (header comment, "The time"): whether it may be read at all, whether the stop
  // predicate reads it, the limits in microseconds from start_us.
  bool reads_clock = false;
  bool poll_clock = false;
  std::int64_t start_us = 0;
  std::int64_t hard_us = 0;
  std::optional<std::int64_t> soft_us;
  // The node clock and the node cap (header comment, "The node cap").
  std::int64_t nodestime = 0;
  std::optional<std::uint64_t> exact_limit;  // one thread: the search's own node limit
  std::optional<std::uint64_t> sum_cap;      // more threads: the shared count's cap
  std::optional<std::uint64_t> soft_nodes;   // the node clock's soft limit
  // Set to stop every thread: the main thread ended, a limit passed.
  std::atomic<bool> halt{false};
  // More threads under a cap: every thread's polls, one fetch_add each (the shared count).
  std::atomic<std::uint64_t> counted{0};
  // The helpers' polls answered "go on" so far, for the info records (approximate).
  std::atomic<std::uint64_t> helper_polled{0};
  std::vector<std::uint64_t> helper_nodes;   // each helper's count, written before its join
  std::vector<std::uint64_t> helper_q_nodes; // each helper's q-nodes, written before its join
  std::vector<char> helper_failed;
  // The main thread's root searches (header comment, "The root's detector in the end record").
  RootWatch root_watch;
};

namespace {

// The engine whose search thread this is, if any (a sink runs on its main search thread).
thread_local const Engine* tl_search_engine = nullptr;

struct SearchThreadMark {
  explicit SearchThreadMark(const Engine* e) noexcept { tl_search_engine = e; }
  ~SearchThreadMark() { tl_search_engine = nullptr; }
  SearchThreadMark(const SearchThreadMark&) = delete;
  SearchThreadMark& operator=(const SearchThreadMark&) = delete;
};

// The run whose main thread this is, while its search runs (header comment, "The root's
// detector in the end record"): set by Engine::search on the main search thread only.
thread_local RootWatch* tl_root_watch = nullptr;

// The main thread's detector: counts a call made on the root's own state, then asks the rules
// engine's detector with the budget the search gave.
t5d::MateResult watched_detect_mate(const t5d::GameState& s, t5d::Detector detector, const t5d::SearchBudget& budget) {
  RootWatch* w = tl_root_watch;
  if (w != nullptr && &s == w->root) ++w->calls;
  return t5d::detect_mate(s, detector, budget);
}

// The main thread's report of each node: at the root, one root search ends.
void note_node(const NodeReport& rep) {
  RootWatch* w = tl_root_watch;
  if (w == nullptr || rep.ply != 0) return;
  note_root_search(w->record, rep.detector, w->calls, rep.detector_stop);
  w->calls = 0;
}

struct RootRunMark {
  RootRunMark(RootWatch* watch, const t5d::GameState* root) noexcept {
    watch->root = root;
    tl_root_watch = watch;
  }
  ~RootRunMark() { tl_root_watch = nullptr; }
  RootRunMark(const RootRunMark&) = delete;
  RootRunMark& operator=(const RootRunMark&) = delete;
};

std::string refused_on_search_thread(const char* what) {
  return std::string(what) +
         ": refused on the engine's own search thread (from a sink): it would wait for the thread it runs on";
}

}  // namespace

int go_depth(std::optional<int> asked, int deepest) noexcept { return asked ? std::clamp(*asked, 1, deepest) : deepest; }

EndKind end_kind_of(const SearchOutcome& out) noexcept {
  if (out.turn) return EndKind::Turn;
  // A search cut short proves nothing about the root: never a verdict then.
  if (!out.stopped) {
    if (proves_loss(out.result)) return EndKind::Mated;
    if (out.result == SearchResult{0, Bound::Exact, true}) return EndKind::Stalemated;
  }
  return EndKind::NoTurn;
}

Engine::Engine(EngineSeams seams)
    : seams_(std::move(seams)), net_(std::make_unique<Net>(bootstrap_net())), position_(startpos()) {}

Engine::~Engine() {
  stop();
  if (on_search_thread()) {
    // Neither joining its own thread nor detaching it is allowed (header comment, "The sinks").
    std::fputs("fractal: an Engine was destroyed from its own sink; the program cannot go on\n", stderr);
    std::terminate();
  }
  wait();
}

std::int64_t Engine::now_us() {
  if (seams_.clock_us) return seams_.clock_us();
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool Engine::thinking() const {
  std::lock_guard<std::mutex> l(m_);
  return thinking_;
}

Engine::State Engine::state() const {
  std::lock_guard<std::mutex> l(m_);
  return state_;
}

std::size_t Engine::table_entries() const noexcept { return table_ ? table_->entries() : 0; }

int Engine::table_generation() const noexcept { return table_ ? static_cast<int>(table_->generation()) : -1; }

std::size_t Engine::eval_cache_capacity(int thread) const noexcept {
  if (thread < 0 || static_cast<std::size_t>(thread) >= searches_.size()) return 0;
  return searches_[static_cast<std::size_t>(thread)]->evaluator().capacity();
}

std::size_t Engine::eval_cache_occupied(int thread) const noexcept {
  if (thread < 0 || static_cast<std::size_t>(thread) >= searches_.size()) return 0;
  return searches_[static_cast<std::size_t>(thread)]->evaluator().occupied();
}

bool Engine::on_search_thread() const noexcept { return tl_search_engine == this; }

void Engine::join_main() {
  if (!main_.joinable()) return;
  waiting_.fetch_add(1);
  main_.join();
  waiting_.fetch_sub(1);
  joined_.fetch_add(1);
}

std::optional<std::string> Engine::settle(const char* what) {
  if (thinking()) return std::string(what) + ": refused while a search runs";
  // Not thinking: a go's main thread may still be in its end sink. Wait for it to end, so that
  // nothing below runs beside it or touches its run.
  join_main();
  return std::nullopt;
}

SearchOptions Engine::search_options() const {
  SearchOptions o;
  const MemoryDivision d = division();
  o.eval_cache = static_cast<std::size_t>(d.cache_entries);
  o.table_entries = static_cast<std::size_t>(d.table_entries);
  o.root_detector_retries = retries_;
  o.turn_finder = turn_finder_;
  o.quiescence_generator_nodes = quiescence_generator_nodes_;
  // A test seam (EngineSeams::search_options), unset in play.
  if (seams_.search_options) seams_.search_options(o);
  // The engine owns the table's generation (header comment, "The threads"), whatever the seam did.
  o.new_generation = false;
  return o;
}

std::optional<std::string> Engine::memory_note() const {
  const MemoryDivision d = division();
  if (d.fits) return std::nullopt;
  return "Hash " + std::to_string(hash_mib_) + " MiB cannot hold what " + std::to_string(threads_) + " thread(s) keep (" +
         std::to_string(d.reserved() / kMiB) + " MiB reserved) and a table: the table takes its least, " +
         std::to_string(d.table_bytes) + " bytes";
}

std::optional<std::string> Engine::set_option(std::string_view name, std::string_view value) {
  if (on_search_thread()) return refused_on_search_thread("setoption");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("setoption")) return e;
  std::int64_t v = 0;
  if (same_name(name, "Threads")) {
    if (auto e = read_spin("Threads", value, kThreadsMin, kThreadsMax, v)) return e;
    if (v != threads_) dirty_ = true;
    threads_ = static_cast<int>(v);
    return std::nullopt;
  }
  if (same_name(name, "Hash")) {
    if (auto e = read_spin("Hash", value, kHashMinMiB, kHashMaxMiB, v)) return e;
    if (v != hash_mib_) dirty_ = true;
    hash_mib_ = v;
    return std::nullopt;
  }
  if (same_name(name, "MoveOverhead")) {
    if (auto e = read_spin("MoveOverhead", value, kMoveOverheadMin, kMoveOverheadMax, v)) return e;
    move_overhead_ = v;
    return std::nullopt;
  }
  if (same_name(name, "Nodestime")) {
    if (auto e = read_spin("Nodestime", value, kNodestimeMin, kNodestimeMax, v)) return e;
    nodestime_ = v;
    return std::nullopt;
  }
  if (same_name(name, "EvalFile")) {
    std::unique_ptr<Net> net;
    try {
      if (value.empty()) {
        net = std::make_unique<Net>(bootstrap_net());
      } else {
        net = std::make_unique<Net>(load_net_file(std::filesystem::path(std::string(value))).net);
      }
    } catch (const std::exception& e) {
      return "EvalFile: " + std::string(value) + ": " + e.what();
    }
    if (!net->validated()) return "EvalFile: " + std::string(value) + ": the net is not validated";
    // The searches hold a reference to the net: they go first.
    searches_.clear();
    table_.reset();
    net_ = std::move(net);
    eval_file_ = std::string(value);
    dirty_ = true;
    return std::nullopt;
  }
  return "setoption: no option named '" + std::string(name) + "'";
}

std::optional<std::string> Engine::set_root_detector_retries(int retries) {
  if (on_search_thread()) return refused_on_search_thread("root detector retries");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("root detector retries")) return e;
  if (retries < 0 || retries > kMaxRootDetectorRetries) {
    return "root detector retries: " + std::to_string(retries) + " is out of range 0 .. " + std::to_string(kMaxRootDetectorRetries);
  }
  if (retries != retries_) dirty_ = true;
  retries_ = retries;
  return std::nullopt;
}

std::optional<std::string> Engine::set_turn_finder(TurnFinderUse use) {
  if (on_search_thread()) return refused_on_search_thread("turn finder");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("turn finder")) return e;
  if (use != TurnFinderUse::Off && use != TurnFinderUse::AfterDetector && use != TurnFinderUse::BeforeDetector) {
    return "turn finder: " + std::to_string(static_cast<int>(use)) + " is none of its uses";
  }
  if (use != turn_finder_) dirty_ = true;
  turn_finder_ = use;
  return std::nullopt;
}

std::optional<std::string> Engine::set_quiescence_generator_nodes(std::uint64_t nodes) {
  if (on_search_thread()) return refused_on_search_thread("quiescence generator nodes");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("quiescence generator nodes")) return e;
  if (nodes != quiescence_generator_nodes_) dirty_ = true;
  quiescence_generator_nodes_ = nodes;
  return std::nullopt;
}

std::optional<std::string> Engine::build() {
  if (!dirty_) return std::nullopt;
  searches_.clear();
  table_.reset();
  const MemoryDivision d = division();
  try {
    table_ = std::make_shared<TranspositionTable>(static_cast<std::size_t>(d.table_entries));
    SearchOptions o = search_options();
    for (int i = 0; i < d.threads; ++i) {
      SearchSeams s;
      s.should_stop = [this, i]() { return poll(i); };
      // The root's mate check is the main thread's alone (header comment, "The threads"); its looks count no node.
      if (i > 0) o.root_mate_check = false;
      if (i == 0) {
        s.told_to_stop = [this]() { return told_to_stop(); };
        s.on_iteration = [this](const IterationReport& it) { on_iteration(it); };
        // The root searches, seen for the end record (header comment): the main thread only.
        s.on_node = [](const NodeReport& rep) { note_node(rep); };
        s.detect_mate = &watched_detect_mate;
      }
      searches_.push_back(std::make_unique<Search>(*net_, o, std::move(s), table_));
    }
  } catch (const std::exception& e) {
    searches_.clear();
    table_.reset();
    return std::string("the engine could not build its searches: ") + e.what();
  }
  dirty_ = false;
  return std::nullopt;
}

std::optional<std::string> Engine::prepare() {
  if (on_search_thread()) return refused_on_search_thread("prepare");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("prepare")) return e;
  return build();
}

std::optional<std::string> Engine::new_game() {
  if (on_search_thread()) return refused_on_search_thread("new game");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("new game")) return e;
  if (dirty_) return std::nullopt;  // the next build makes an empty table
  searches_.front()->clear();       // the shared table, for every search, bound again
  for (auto& s : searches_) {
    s->clear_heuristics();          // every thread's history and killers (search.hpp)
    s->evaluator().clear();
  }
  return std::nullopt;
}

std::optional<std::string> Engine::set_position(GamePosition position) {
  if (on_search_thread()) return refused_on_search_thread("position");
  std::lock_guard<std::mutex> j(join_m_);
  if (auto e = settle("position")) return e;
  position_ = std::move(position);
  return std::nullopt;
}

std::optional<std::string> Engine::go(const GoLimits& limits, EngineSink sink) {
  if (on_search_thread()) return refused_on_search_thread("go");
  std::lock_guard<std::mutex> j(join_m_);
  if (thinking()) return std::string("go: a search is running");
  join_main();
  auto run = std::make_unique<Run>();
  run->limits = limits;
  run->sink = std::move(sink);
  run->failure = build();
  run->threads = threads_;
  run->nodestime = nodestime_;
  run->mid_turn = !position_.partial.empty();
  // The depth (header comment, "The time"): the search's greatest depth, which a limit above it
  // is clamped to. With no searches built the go fails (run->failure) and searches nothing.
  const int deepest = searches_.empty() ? 1 : searches_.front()->max_depth();
  run->depth = go_depth(limits.depth, deepest);

  // The time (header comment): the mover's clock or movetime, unless infinite.
  TimeLimits tl;
  if (!limits.infinite) {
    const t5d::Colour mover = position_.turn_start.to_move();
    const SideClock& c = limits.clocks[static_cast<std::size_t>(t5d::index_of(mover))];
    TimeInputs in;
    in.time = c.time;
    in.increment = c.increment;
    in.delay = c.delay;
    in.timeline_delay = c.timeline_delay;
    in.active_timelines = active_timelines(position_.turn_start);
    in.overhead = move_overhead_;
    in.movetime = limits.movetime;
    tl = time_limits(in);
  }
  const bool bounded = tl.hard.has_value() || limits.depth.has_value() || limits.nodes.has_value();
  run->waits_for_stop = limits.infinite || !bounded;
  std::optional<std::uint64_t> cap = limits.nodes;
  if (nodestime_ > 0) {
    if (tl.hard) {
      const std::uint64_t hard = ms_to_nodes(*tl.hard, nodestime_);
      cap = cap ? std::min(*cap, hard) : hard;
    }
    if (tl.soft) run->soft_nodes = ms_to_nodes(*tl.soft, nodestime_);
  } else if (tl.hard) {
    run->poll_clock = true;
    run->hard_us = *tl.hard * 1000;  // at most 2^40 x 1,000
    if (tl.soft) run->soft_us = *tl.soft * 1000;
  }
  if (run->threads == 1) {
    run->exact_limit = cap;
  } else {
    run->sum_cap = cap;
  }
  // NE4: no clock on the node clock, nor for one thread under a node limit and no limit in ms.
  const bool counted = nodestime_ > 0 || (run->threads == 1 && limits.nodes.has_value() && !tl.hard);
  run->reads_clock = !counted;
  run->helper_nodes.assign(static_cast<std::size_t>(std::max(run->threads - 1, 0)), 0);
  run->helper_q_nodes.assign(run->helper_nodes.size(), 0);
  run->helper_failed.assign(run->helper_nodes.size(), 0);
  // The table's new generation, once a go, here, before any search thread starts: its only
  // writer (header comment, "The threads").
  if (!run->failure && table_) table_->new_search();
  if (run->reads_clock) run->start_us = now_us();

  {
    std::lock_guard<std::mutex> l(m_);
    thinking_ = true;
    state_ = State::Searching;
    stop_.store(false);
  }
  run_ = std::move(run);
  try {
    main_ = std::thread([this]() { main_thread(run_.get()); });
  } catch (const std::exception& e) {
    // Refused: no end record comes. The table's generation has advanced all the same (header
    // comment, "The threads"), and thinking() was true for a moment: a waiter is told it ended.
    {
      std::lock_guard<std::mutex> l(m_);
      thinking_ = false;
      state_ = State::Idle;
    }
    cv_.notify_all();
    return std::string("go: no thread could be started: ") + e.what();
  }
  started_.fetch_add(1);
  return std::nullopt;
}

void Engine::stop() {
  {
    std::lock_guard<std::mutex> l(m_);
    stop_.store(true);
  }
  cv_.notify_all();
}

std::optional<std::string> Engine::wait() {
  if (on_search_thread()) return refused_on_search_thread("wait");
  std::lock_guard<std::mutex> j(join_m_);
  {
    std::unique_lock<std::mutex> l(m_);
    cv_.wait(l, [this]() { return !thinking_; });
  }
  join_main();  // after the end sink has returned
  return std::nullopt;
}

// ==== The threads ====================================================================

bool Engine::told_to_stop() {
  Run& r = *run_;
  if (stop_.load(std::memory_order_relaxed)) return true;
  // The wall clock's hard limit, tested by every thread (header comment, "The time"): whichever
  // thread is on a core when it passes sees it and halts the others.
  if (r.poll_clock && now_us() - r.start_us >= r.hard_us) {
    r.halt.store(true);
    return true;
  }
  return false;
}

bool Engine::poll(int thread) {
  Run& r = *run_;
  if (r.halt.load(std::memory_order_relaxed) || told_to_stop()) return true;
  // The shared count (more threads under a cap): at most N polls answer "go on".
  if (r.sum_cap && r.counted.fetch_add(1, std::memory_order_relaxed) >= *r.sum_cap) {
    r.halt.store(true);
    return true;
  }
  if (thread != 0) r.helper_polled.fetch_add(1, std::memory_order_relaxed);
  return false;
}

std::optional<std::int64_t> Engine::record_time(const Run& run, std::uint64_t nodes) {
  if (run.nodestime > 0) return nodes_to_ms(nodes, run.nodestime);
  if (!run.reads_clock) return std::nullopt;
  return std::max<std::int64_t>(0, now_us() - run.start_us) / 1000;
}

void Engine::on_iteration(const IterationReport& it) {
  Run& r = *run_;
  if (!it.complete) return;
  InfoRecord rec;
  rec.depth = it.depth;
  rec.result = it.result;
  rec.main_nodes = it.nodes;
  rec.nodes = it.nodes + r.helper_polled.load(std::memory_order_relaxed);
  rec.time = record_time(r, rec.nodes);
  rec.nps = rec.time ? nodes_per_second(rec.nodes, *rec.time) : 0;
  rec.line = it.line;
  rec.researches = it.researches;
  if (r.sink.info) r.sink.info(rec);
  // The soft limit, after a complete iteration: the next root is refused.
  if (r.soft_nodes && rec.nodes >= *r.soft_nodes) r.halt.store(true);
  if (r.soft_us && now_us() - r.start_us >= *r.soft_us) r.halt.store(true);
}

void Engine::helper(Run& run, int index) {
  const SearchThreadMark mark(this);
  live_.fetch_add(1);
  const auto k = static_cast<std::size_t>(index - 1);
  try {
    if (seams_.on_thread) seams_.on_thread(index);
    // Told to stop before its search began (stop(), or a limit that halted the run): it does not
    // search, its count stays 0, and that is not a failure.
    if (!stop_.load() && !run.halt.load()) {
      const t5d::GameState root(position_.turn_start);  // this thread's own copy
      Search& s = *searches_[static_cast<std::size_t>(index)];
      s.set_node_limit(std::nullopt);
      const SearchOutcome h = s.run(root, run.depth);
      run.helper_nodes[k] = h.counters.nodes;
      run.helper_q_nodes[k] = h.counters.q_nodes;
    }
  } catch (...) {
    run.helper_failed[k] = 1;
  }
  t5d::detail::pool::trim();  // each thread trims itself (G1a ruling 3)
  try {
    if (seams_.on_thread_end) seams_.on_thread_end(index);
  } catch (...) {
    run.helper_failed[k] = 1;
  }
  live_.fetch_sub(1);
}

EndRecord Engine::search(Run& run) {
  EndRecord end;
  end.threads = run.threads;
  if (run.failure) {
    end.kind = EndKind::Failed;
    end.reason = *run.failure;
    return end;
  }
  if (run.mid_turn) {
    end.kind = EndKind::MidTurn;
    end.reason = "the position ends in the middle of a turn; only a turn's start is searched";
    return end;
  }
  if (seams_.on_thread) seams_.on_thread(0);

  // The helpers, joined on every way out of this scope (an exception included). They enter
  // Search::run as they start: the generation was advanced by go() before any of them. A
  // helper that cannot be started counts as a failure, and the search goes on with those that
  // were. Starting a thread takes time, the more so while the helpers already started search
  // beside this one: once a timed go's hard limit has passed, or stop() has been called, or the
  // run has been halted (a node cap reached), no more are started (their counts stay 0), so that
  // starting them cannot hold the main thread's first poll past the limit, and no helper searches
  // a first root that nothing would poll.
  std::vector<std::thread> helpers;
  struct Joiner {
    Run& run;
    std::vector<std::thread>& helpers;
    std::atomic<std::uint64_t>& joined;
    ~Joiner() {
      run.halt.store(true);
      for (auto& h : helpers) {
        h.join();
        joined.fetch_add(1);
      }
    }
  } joiner{run, helpers, joined_};
  helpers.reserve(static_cast<std::size_t>(run.threads - 1));
  int unstarted = 0;
  for (int i = 1; i < run.threads; ++i) {
    if (stop_.load() || run.halt.load()) break;
    if (run.poll_clock && now_us() - run.start_us >= run.hard_us) break;
    try {
      helpers.emplace_back([this, &run, i]() { helper(run, i); });
      started_.fetch_add(1);
    } catch (const std::exception&) {
      unstarted = run.threads - i;
      break;
    }
  }

  SearchOutcome out;
  {
    const t5d::GameState root(position_.turn_start);  // the main thread's own copy
    const RootRunMark mark(&run.root_watch, &root);
    Search& s = *searches_.front();
    s.set_node_limit(run.exact_limit);
    out = s.run(root, run.depth);
  }
  run.halt.store(true);
  for (auto& h : helpers) {
    h.join();
    joined_.fetch_add(1);
  }
  helpers.clear();

  end.result = out.result;
  end.depth = out.depth;
  end.interrupted = out.interrupted;
  end.stopped = out.stopped;
  end.turn_from = out.turn_from;
  end.line = out.line;
  end.counters = out.counters;
  end.root_detector = run.root_watch.record;
  end.mate_check = out.mate_check;
  end.thread_nodes.reserve(static_cast<std::size_t>(run.threads));
  end.thread_nodes.push_back(out.counters.nodes);
  end.thread_q_nodes.reserve(static_cast<std::size_t>(run.threads));
  end.thread_q_nodes.push_back(out.counters.q_nodes);
  end.depth_asked = run.depth;
  end.nodes = out.counters.nodes;
  for (std::size_t k = 0; k < run.helper_nodes.size(); ++k) {
    end.thread_nodes.push_back(run.helper_nodes[k]);
    end.thread_q_nodes.push_back(run.helper_q_nodes[k]);
    end.nodes += run.helper_nodes[k];
    if (run.helper_failed[k] != 0) ++end.helper_failures;
  }
  end.helper_failures += unstarted;
  end.kind = end_kind_of(out);
  if (end.kind == EndKind::Turn) end.turn = out.turn;
  if (end.kind == EndKind::NoTurn) {
    end.reason = out.stopped ? "the search was cut short before a legal turn was found or proven absent"
                             : "no legal turn was found, and none was proven absent: the turn generator and the detector stopped";
  }
  return end;
}

void Engine::main_thread(Run* run) {
  const SearchThreadMark mark(this);
  live_.fetch_add(1);
  EndRecord end;
  const auto failed = [&end, run](const char* what) {
    end = EndRecord{};
    end.threads = run->threads;
    end.kind = EndKind::Failed;
    end.reason = what != nullptr ? std::string("the search failed: ") + what : std::string("the search failed");
  };
  // The search, the end record's time (a clock read) and the seam at the thread's end: whatever
  // throws among them ends the go Failed, with its one end record.
  try {
    end = search(*run);
    if (end.kind != EndKind::MidTurn && end.kind != EndKind::Failed) {
      end.time = record_time(*run, end.nodes);
      end.nps = end.time ? nodes_per_second(end.nodes, *end.time) : 0;
    }
  } catch (const std::exception& e) {
    failed(e.what());
  } catch (...) {
    failed(nullptr);
  }
  t5d::detail::pool::trim();  // each thread trims itself (G1a ruling 3)
  try {
    if (seams_.on_thread_end) seams_.on_thread_end(0);
  } catch (const std::exception& e) {
    failed(e.what());
  } catch (...) {
    failed(nullptr);
  }
  {
    std::unique_lock<std::mutex> l(m_);
    if (run->waits_for_stop) {
      state_ = State::WaitingForStop;
      cv_.wait(l, [this]() { return stop_.load(); });
    }
    // Thinking ends BEFORE the end record is handed over (header comment): a call from another
    // thread now waits for this thread to end instead of being refused.
    thinking_ = false;
    state_ = State::Idle;
  }
  cv_.notify_all();
  try {
    if (run->sink.end) run->sink.end(end);
  } catch (...) {
    // Delivered once, whatever the sink does.
  }
  live_.fetch_sub(1);
}

}  // namespace fractal

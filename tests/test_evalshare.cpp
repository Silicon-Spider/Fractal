// tests/test_evalshare.cpp - the tests of NN12's tool, the evaluation's share of search time: the
// library of fractal-evalshare (tools/bench/evalshare.hpp, whose header comment defines what is
// tested here; docs/SPEC.md 8.5, NN12).
//
// New code, written for Fractal from the spec's text and the session's brief. It reads the copied
// engine through its public headers and the test net of tests/search_reference.hpp; it implements
// no rule and takes no position or test from any other implementation or engine. Its records are
// two short games of the standard board written here from the rulebook's notation, and one longer
// game of one timeline (knights out and back) whose boards pass 50, written here the same way. No case starts
// a thread or depends on how long anything took: the times a case compares are planted, and a
// case that searches compares counts, results and whether a timer read anything. Files go under a
// directory of the case's own (tests/own_dir.hpp).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "evalshare.hpp"
#include "own_dir.hpp"
#include "search_reference.hpp"
#include "t5d/state.hpp"
#include "test_framework.hpp"

namespace {

namespace es = fractal_evalshare;
using fractal_search_test::net1;
using t5d::GameState;

// ---- the records -----------------------------------------------------------------------------------

// Two games of the standard board: Scholar's mate (eight turn starts, the last mated) and a queen's
// gambit (five turn starts, the first the same position as the first game's): twelve distinct.
struct Records {
  fractal_test::OwnDir dir{"fractal-test-evalshare"};
  std::string records;
  int outputs = 0;
  Records() {
    const std::string header = "[Board \"Standard - Turn Zero\"]\n[Mode \"5D\"]\n";
    std::ofstream(dir.path() / "t0db-0001.5dpgn") << header << "1. e4 / e5\n2. Qh5 / Nc6\n3. Bc4 / Nf6\n4. Qxf7\n";
    std::ofstream(dir.path() / "t0db-0002.5dpgn") << header << "1. d4 / d5\n2. c4 / e6\n";
    records = dir.path().string();
  }
  std::string file(const std::string& name) const { return (dir.path() / name).string(); }
};

constexpr std::size_t kDistinct = 12;

struct Ran {
  int status = -1;
  std::string text;
};

// The program run with `args`, its text written to a file of the records' own directory. Unless
// `own_net`, test net 1 is handed to it made once (tests/search_reference.hpp's), not made again
// for each run: a test net takes longer to make than these searches take.
Ran program(Records& r, const std::vector<std::string>& args, const es::Seams& seams = {}, bool own_net = false) {
  const std::string path = r.file("out-" + std::to_string(r.outputs++) + ".txt");
  std::FILE* out = std::fopen(path.c_str(), "w+b");
  if (out == nullptr) throw std::runtime_error("cannot write " + path);
  es::Seams with_net = seams;
  if (!own_net && !with_net.net) {
    with_net.net = [](const es::Settings& st) -> const fractal::Net* { return !st.bootstrap && st.seed == 1 ? &net1() : nullptr; };
  }
  Ran ran;
  ran.status = es::run_program(args, out, with_net);
  std::fclose(out);
  std::ifstream in(path, std::ios::binary);
  ran.text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return ran;
}

std::vector<std::string> base(const Records& r, std::initializer_list<std::string> more = {}) {
  std::vector<std::string> a = {"--records", r.records, "--depth", "1", "--passes", "1", "--no-pin"};
  for (const std::string& m : more) a.push_back(m);
  return a;
}

bool has(const std::string& text, const std::string& part) {
  const bool found = text.find(part) != std::string::npos;
  if (!found) std::printf("  NOT IN THE TEXT: %s\n", part.c_str());
  return found;
}

// The cells of the table row of `name` ("| all | ..."), as text.
std::vector<std::string> row_of(const std::string& text, const std::string& name) {
  const std::size_t at = text.find("\n| " + name + " | ");
  if (at == std::string::npos) return {};
  const std::string line = text.substr(at + 3, text.find('\n', at + 1) - at - 3);
  std::vector<std::string> cells;
  std::istringstream in(line);
  std::string cell;
  while (std::getline(in, cell, '|')) {
    const std::size_t a = cell.find_first_not_of(' ');
    const std::size_t b = cell.find_last_not_of(' ');
    cells.push_back(a == std::string::npos ? "" : cell.substr(a, b - a + 1));
  }
  return cells;
}

bool near(double a, double b) { return std::fabs(a - b) <= 1e-12 * (1.0 + std::fabs(b)); }

// A planted run: its times and its counts.
es::Run planted(bool timed, std::uint64_t search_ns, std::uint64_t eval_ns, std::uint64_t nodes, std::uint64_t evaluations) {
  es::Run r;
  r.timed = timed;
  r.search_ns = search_ns;
  r.eval_ns = timed ? eval_ns : 0;
  r.counters.nodes = nodes;
  r.counters.evaluations = evaluations;
  r.evaluator_evaluations = evaluations;
  r.depth = 1;
  r.result = fractal::SearchResult{17, fractal::Bound::Exact, false};
  return r;
}

// `count` of the records' positions, their board counts replaced by `boards` (the bucket is read
// from that field alone).
std::vector<es::Position> positions_with_boards(const Records& r, const std::vector<std::size_t>& boards) {
  es::PositionSet set = es::read_positions(r.records, 1);
  if (set.positions.size() < boards.size()) throw std::logic_error("too few positions");
  std::vector<es::Position> out;
  for (std::size_t i = 0; i < boards.size(); ++i) {
    out.push_back(std::move(set.positions[i]));
    out.back().boards = boards[i];
  }
  return out;
}

// ---- the share, by hand -----------------------------------------------------------------------------

TEST(evalshare_the_share_by_hand_on_planted_times) {
  Records r;
  // A in the first bucket, B in the second; three passes of planted times (ns).
  const std::vector<es::Position> ps = positions_with_boards(r, {10, 60});
  es::Measurement m;
  const std::uint64_t on_a[3] = {1000, 1100, 1200}, ev_a[3] = {400, 500, 300}, off_a[3] = {900, 1000, 1150};
  const std::uint64_t on_b[3] = {2000, 2100, 1900}, ev_b[3] = {1200, 1000, 1100}, off_b[3] = {1800, 2000, 1850};
  for (int p = 0; p < 3; ++p) {
    m.on.push_back({planted(true, on_a[p], ev_a[p], 10, 7), planted(true, on_b[p], ev_b[p], 20, 20)});
    m.off.push_back({planted(false, off_a[p], 0, 10, 7), planted(false, off_b[p], 0, 20, 20)});
  }
  const es::Summary s = es::summarise(ps, m);
  CHECK(s.refusals.empty());
  const es::BucketFigures& a = s.buckets[0];
  const es::BucketFigures& b = s.buckets[1];
  const es::BucketFigures& all = s.buckets[es::kAll];
  CHECK_EQ(a.positions, std::size_t{1});
  CHECK_EQ(b.positions, std::size_t{1});
  CHECK_EQ(all.positions, std::size_t{2});
  CHECK_EQ(s.buckets[2].positions, std::size_t{0});
  CHECK_EQ(all.nodes, std::uint64_t{30});
  CHECK_EQ(all.evaluations, std::uint64_t{27});
  CHECK(near(a.evaluations_a_node, 0.7));
  CHECK(near(all.evaluations_a_node, 0.9));
  // The share: evaluation time over timed search time, per pass; the median pass and the extremes.
  CHECK(near(a.share.median, 0.4));
  CHECK(near(a.share.lowest, 0.25));
  CHECK(near(a.share.highest, 500.0 / 1100.0));
  CHECK(near(b.share.median, 1100.0 / 1900.0));
  CHECK(near(b.share.lowest, 1000.0 / 2100.0));
  CHECK(near(b.share.highest, 0.6));
  CHECK(near(all.share.median, 1500.0 / 3200.0));
  CHECK(near(all.share.lowest, 1400.0 / 3100.0));
  CHECK(near(all.share.highest, 1600.0 / 3000.0));
  // The clock's cost: (timed - untimed) / untimed; the share less the clock.
  CHECK(near(a.clock_cost.median, 0.1));
  CHECK(near(a.clock_cost.lowest, 50.0 / 1150.0));
  CHECK(near(a.clock_cost.highest, 100.0 / 900.0));
  CHECK(near(a.share_less_clock.median, 300.0 / 900.0));
  CHECK(near(all.clock_cost.median, (3200.0 - 3000.0) / 3000.0));
  CHECK(near(all.share_less_clock.median, (1500.0 - 200.0) / 3000.0));
  // The seconds: the median pass's sum.
  CHECK(near(a.search_s.median, 1100e-9));
  CHECK(near(a.untimed_s.median, 1000e-9));
  CHECK(near(a.eval_s.median, 400e-9));
  CHECK(near(all.search_s.median, 3100e-9));
  CHECK(near(all.eval_s.lowest, 1400e-9));
  CHECK(near(all.eval_s.highest, 1600e-9));
  // An even number of passes: the mean of the middle two.
  es::Measurement two;
  two.on = {m.on[0], m.on[1]};
  two.off = {m.off[0], m.off[1]};
  const es::Summary s2 = es::summarise(ps, two);
  CHECK(near(s2.buckets[0].share.median, 0.5 * (0.4 + 500.0 / 1100.0)));
  std::printf("  planted: share %.4f (%.4f-%.4f) under 50, %.4f at 50-99, %.4f over all; clock %.4f; less the clock %.4f; two passes %.4f\n",
              a.share.median, a.share.lowest, a.share.highest, b.share.median, all.share.median, a.clock_cost.median,
              a.share_less_clock.median, s2.buckets[0].share.median);
  // Not vacuous: the buckets' shares differ, so a share read from the wrong one would show.
  CHECK(!near(a.share.median, b.share.median));
}

// ---- evaluation time against search time, and the two ways ---------------------------------------

TEST(evalshare_evaluation_time_is_read_and_never_above_search_time) {
  Records r;
  const es::PositionSet set = es::read_positions(r.records, 1);
  REQUIRE(set.positions.size() == kDistinct);
  const fractal::SearchOptions o = es::search_options(es::read_settings(base(r)));
  std::size_t evaluated = 0;
  std::uint64_t evals = 0;
  for (std::size_t i = 0; i < set.positions.size(); i += 3) {
    const es::Run on = es::search_once(net1(), o, set.positions[i].state, 1, true);
    CHECK(on.timed);
    CHECK(on.eval_ns <= on.search_ns);
    if (on.counters.evaluations > 0) {
      ++evaluated;
      evals += on.counters.evaluations;
      CHECK(on.eval_ns > 0);
    }
    CHECK_EQ(on.evaluator_evaluations, on.counters.evaluations);
  }
  std::printf("  timed searches of %zu positions at depth 1: %llu evaluations, each search's evaluation time read and within its search time\n",
              evaluated, static_cast<unsigned long long>(evals));
  // Not vacuous: positions evaluated.
  CHECK(evaluated >= 3);
}

TEST(evalshare_evaluation_time_is_the_sum_of_the_four_phases) {
  // Planted: each phase a different power of ten, so a phase left out or counted twice shows.
  fractal::EvaluatorTimes t;
  t.facts = 1;
  t.records = 10;
  t.leaving = 100;
  t.head = 1000;
  CHECK_EQ(es::evaluation_ns(t), std::uint64_t{1111});
  CHECK_EQ(es::evaluation_ns(fractal::EvaluatorTimes{}), std::uint64_t{0});
  // Real timed searches: each run's evaluation time is its four phases' sum, summed here by hand,
  // and over the runs every phase read some time.
  Records r;
  const es::PositionSet set = es::read_positions(r.records, 1);
  REQUIRE(set.positions.size() == kDistinct);
  const fractal::SearchOptions o = es::search_options(es::read_settings(base(r)));
  fractal::EvaluatorTimes total;
  std::size_t runs = 0;
  for (std::size_t i = 0; i < set.positions.size(); i += 4) {
    const es::Run on = es::search_once(net1(), o, set.positions[i].state, 1, true);
    CHECK_EQ(on.eval_ns, on.phases.facts + on.phases.records + on.phases.leaving + on.phases.head);
    const es::Run off = es::search_once(net1(), o, set.positions[i].state, 1, false);
    CHECK_EQ(off.phases.facts + off.phases.records + off.phases.leaving + off.phases.head, std::uint64_t{0});
    total.facts += on.phases.facts;
    total.records += on.phases.records;
    total.leaving += on.phases.leaving;
    total.head += on.phases.head;
    ++runs;
  }
  CHECK(total.facts > 0);
  CHECK(total.records > 0);
  CHECK(total.leaving > 0);
  CHECK(total.head > 0);
  std::printf("  planted phases 1+10+100+1000 = %llu; %zu timed searches, each its four phases' sum, every phase read (facts %llu, records "
              "%llu, leaving %llu, head %llu ns)\n",
              static_cast<unsigned long long>(es::evaluation_ns(t)), runs, static_cast<unsigned long long>(total.facts),
              static_cast<unsigned long long>(total.records), static_cast<unsigned long long>(total.leaving),
              static_cast<unsigned long long>(total.head));
  // Not vacuous: searches were compared.
  CHECK(runs >= 3);
}

TEST(evalshare_timed_and_untimed_searches_are_the_same_search) {
  Records r;
  const es::PositionSet set = es::read_positions(r.records, 1);
  REQUIRE(set.positions.size() == kDistinct);
  const fractal::SearchOptions o = es::search_options(es::read_settings(base(r)));
  std::uint64_t nodes = 0;
  std::size_t compared = 0;
  for (const int depth : {1, 2}) {
    for (std::size_t i = 0; i < set.positions.size(); i += depth == 1 ? 4 : set.positions.size()) {
      const es::Run on = es::search_once(net1(), o, set.positions[i].state, depth, true);
      const es::Run off = es::search_once(net1(), o, set.positions[i].state, depth, false);
      CHECK(on.result == off.result);
      CHECK_EQ(on.depth, off.depth);
      CHECK_EQ(on.stopped, off.stopped);
      CHECK_EQ(on.counters.nodes, off.counters.nodes);
      CHECK_EQ(on.counters.evaluations, off.counters.evaluations);
      CHECK(on.counters == off.counters);
      CHECK_EQ(on.evaluator_evaluations, off.evaluator_evaluations);
      CHECK(off.eval_ns == 0);
      CHECK(on.eval_ns > 0);
      nodes += on.counters.nodes;
      ++compared;
    }
  }
  std::printf("  %zu searches at depths 1 and 2, timed and untimed: the same result, nodes, evaluations and counters (%llu nodes); "
              "the untimed read no evaluation time\n",
              compared, static_cast<unsigned long long>(nodes));
  // Not vacuous: searches with nodes below the root.
  CHECK(nodes > compared);
}

// ---- refusals ---------------------------------------------------------------------------------------

TEST(evalshare_a_difference_between_passes_or_ways_is_refused) {
  Records r;
  const std::vector<es::Position> ps = positions_with_boards(r, {10, 10});
  const auto clean = [] {
    es::Measurement m;
    for (int p = 0; p < 2; ++p) {
      m.on.push_back({planted(true, 1000, 400, 10, 7), planted(true, 1000, 400, 12, 9)});
      m.off.push_back({planted(false, 900, 0, 10, 7), planted(false, 900, 0, 12, 9)});
    }
    return m;
  };
  CHECK(es::summarise(ps, clean()).refusals.empty());
  // A later pass's timed run with another node count.
  es::Measurement a = clean();
  a.on[1][1].counters.nodes += 1;
  const es::Summary sa = es::summarise(ps, a);
  REQUIRE(sa.refusals.size() == 1);
  CHECK(has(sa.refusals[0], "pass 2, timed, differs from pass 1, timed, in the counter nodes"));
  // An untimed run of the first pass with another value.
  es::Measurement b = clean();
  b.off[0][0].result.value += 1;
  const es::Summary sb = es::summarise(ps, b);
  REQUIRE(sb.refusals.size() == 1);
  CHECK(has(sb.refusals[0], "pass 1, untimed, differs from pass 1, timed, in the result"));
  // Another evaluation count, through the counters, and another stopped flag.
  es::Measurement c = clean();
  c.off[1][0].counters.evaluations += 1;
  c.off[1][0].evaluator_evaluations += 1;
  c.on[1][1].stopped = true;
  CHECK_EQ(es::summarise(ps, c).refusals.size(), std::size_t{2});
  // The run's own faults: timers off in the timed run; evaluation time in an untimed one; more
  // evaluation time than search time; the evaluator's count not the search's.
  es::Measurement d = clean();
  d.on[0][0].eval_ns = 0;
  d.off[1][1].eval_ns = 5;
  d.on[1][0].eval_ns = 2000;
  d.on[1][1].evaluator_evaluations = 12;
  const es::Summary sd = es::summarise(ps, d);
  // Five: the four faults, and the evaluator's count also differs from the first pass's.
  REQUIRE_EQ(sd.refusals.size(), std::size_t{5});
  CHECK(has(sd.refusals[0], "pass 1, timed, 7 evaluations, no evaluation time"));
  CHECK(has(sd.refusals[1], "pass 2, evaluation time 2000 ns above its search time 1000 ns"));
  CHECK(has(sd.refusals[2], "pass 2, the evaluator counted 12 evaluations, the search 9"));
  CHECK(has(sd.refusals[3], "pass 2, timed, differs from pass 1, timed, in the evaluator's evaluations"));
  CHECK(has(sd.refusals[4], "pass 2, untimed, and evaluation time read"));
  // Through the program: a planted run of the second pass refused, exit 1.
  es::Seams seams;
  seams.on_run = [](es::Run& run, std::size_t position, int pass, bool timed) {
    if (position == 1 && pass == 1 && !timed) run.counters.nodes += 1;
  };
  const Ran ran = program(r, base(r, {"--stride", "6", "--passes", "2"}), seams);
  CHECK_EQ(ran.status, 1);
  CHECK(has(ran.text, "refusals: 1\n"));
  CHECK(has(ran.text, "pass 2, untimed, differs from pass 1, timed, in the counter nodes"));
  const Ran plain = program(r, base(r, {"--stride", "6", "--passes", "2"}));
  CHECK_EQ(plain.status, 0);
  CHECK(has(plain.text, "refusals: 0\n"));
  std::printf("  refused: %s; %s; and %zu of a run's own faults; the program exits %d on a planted difference, %d without\n", sa.refusals[0].c_str(),
              sb.refusals[0].c_str(), sd.refusals.size(), ran.status, plain.status);
  // Not vacuous: the clean measurement and run were accepted.
  CHECK(plain.text.find("refusals: 0") != std::string::npos);
}

// ---- the buckets and the stride ----------------------------------------------------------------

TEST(evalshare_the_buckets_edges) {
  CHECK_EQ(es::bucket_of(0), std::size_t{0});
  CHECK_EQ(es::bucket_of(49), std::size_t{0});
  CHECK_EQ(es::bucket_of(50), std::size_t{1});
  CHECK_EQ(es::bucket_of(99), std::size_t{1});
  CHECK_EQ(es::bucket_of(100), std::size_t{2});
  CHECK_EQ(es::bucket_of(199), std::size_t{2});
  CHECK_EQ(es::bucket_of(200), std::size_t{3});
  CHECK_EQ(es::bucket_of(100000), std::size_t{3});
  // Positions at each edge land in their buckets in summarise.
  Records r;
  const std::vector<std::size_t> boards = {49, 50, 99, 100, 199, 200};
  const std::vector<es::Position> ps = positions_with_boards(r, boards);
  es::Measurement m;
  m.on.emplace_back();
  m.off.emplace_back();
  for (std::size_t i = 0; i < ps.size(); ++i) {
    m.on[0].push_back(planted(true, 1000, 100, 1 + i, 1));
    m.off[0].push_back(planted(false, 1000, 0, 1 + i, 1));
  }
  const es::Summary s = es::summarise(ps, m);
  CHECK_EQ(s.buckets[0].positions, std::size_t{1});
  CHECK_EQ(s.buckets[1].positions, std::size_t{2});
  CHECK_EQ(s.buckets[2].positions, std::size_t{2});
  CHECK_EQ(s.buckets[3].positions, std::size_t{1});
  CHECK_EQ(s.buckets[0].nodes, std::uint64_t{1});
  CHECK_EQ(s.buckets[1].nodes, std::uint64_t{2 + 3});
  CHECK_EQ(s.buckets[2].nodes, std::uint64_t{4 + 5});
  CHECK_EQ(s.buckets[3].nodes, std::uint64_t{6});
  CHECK_EQ(s.buckets[es::kAll].positions, ps.size());
  std::printf("  49 | 50, 99 | 100, 199 | 200: %zu, %zu, %zu, %zu positions; %zu over all\n", s.buckets[0].positions, s.buckets[1].positions,
              s.buckets[2].positions, s.buckets[3].positions, s.buckets[es::kAll].positions);
  // Not vacuous: every bucket was met.
  CHECK(s.buckets[0].positions > 0 && s.buckets[3].positions > 0);
}

TEST(evalshare_the_stride_keeps_every_nth_in_record_order) {
  Records r;
  const es::PositionSet one = es::read_positions(r.records, 1);
  REQUIRE(one.positions.size() == kDistinct);
  CHECK_EQ(one.files, std::size_t{2});
  CHECK_EQ(one.replayed, std::size_t{2});
  CHECK_EQ(one.distinct, kDistinct);
  // Record order: the first game's turn starts, then the second's after its first (met already).
  CHECK_EQ(one.positions[0].where, std::string("t0db-0001.5dpgn turn start 0"));
  CHECK_EQ(one.positions[7].where, std::string("t0db-0001.5dpgn turn start 7"));
  CHECK_EQ(one.positions[8].where, std::string("t0db-0002.5dpgn turn start 1"));
  for (const std::size_t stride : {std::size_t{2}, std::size_t{5}, std::size_t{12}, std::size_t{13}}) {
    const es::PositionSet s = es::read_positions(r.records, stride);
    CHECK_EQ(s.distinct, kDistinct);
    std::vector<std::string> want;
    for (std::size_t i = 0; i < kDistinct; i += stride) want.push_back(one.positions[i].where);
    REQUIRE_EQ(s.positions.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) CHECK_EQ(s.positions[i].where, want[i]);
  }
  const es::PositionSet five = es::read_positions(r.records, 5);
  std::printf("  stride 1: %zu positions; stride 5: %zu (%s, %s, %s); strides 12 and 13: 1\n", one.positions.size(), five.positions.size(),
              five.positions[0].where.c_str(), five.positions[1].where.c_str(), five.positions[2].where.c_str());
  // Not vacuous: the stride kept fewer than all.
  CHECK(five.positions.size() < one.positions.size());
}

TEST(evalshare_the_stride_is_taken_in_each_bucket) {
  Records r;
  // Ten positions in record order, in three buckets: indices 0 2 4 6 9 under 50, 1 3 5 8 at 50 to
  // 99, 7 at 100 to 199. A stride of 2 keeps 0 4 9 | 1 5 | 7. Over the whole record order it would
  // keep 0 2 4 6 8, and over the buckets put end to end 0 4 9 3 8.
  const std::vector<std::size_t> boards = {10, 60, 10, 60, 10, 60, 10, 150, 60, 10};
  const std::vector<es::Position> ps = positions_with_boards(r, boards);
  std::vector<std::string> names;
  for (const es::Position& p : ps) names.push_back(p.where);
  const std::vector<es::Position> two = es::stride_by_bucket(positions_with_boards(r, boards), 2);
  const std::vector<std::size_t> want = {0, 4, 9, 1, 5, 7};
  REQUIRE_EQ(two.size(), want.size());
  for (std::size_t i = 0; i < want.size(); ++i) {
    CHECK_EQ(two[i].where, names[want[i]]);
    CHECK_EQ(two[i].boards, boards[want[i]]);
  }
  // A stride of 3: 0 6 | 1 8 | 7. A stride of 1 keeps all, bucket by bucket.
  const std::vector<es::Position> three = es::stride_by_bucket(positions_with_boards(r, boards), 3);
  const std::vector<std::size_t> want3 = {0, 6, 1, 8, 7};
  REQUIRE_EQ(three.size(), want3.size());
  for (std::size_t i = 0; i < want3.size(); ++i) CHECK_EQ(three[i].where, names[want3[i]]);
  const std::vector<es::Position> one = es::stride_by_bucket(positions_with_boards(r, boards), 1);
  const std::vector<std::size_t> want1 = {0, 2, 4, 6, 9, 1, 3, 5, 8, 7};
  REQUIRE_EQ(one.size(), want1.size());
  for (std::size_t i = 0; i < want1.size(); ++i) CHECK_EQ(one[i].where, names[want1[i]]);
  CHECK_THROWS_AS(es::stride_by_bucket({}, 0), std::invalid_argument);
  std::printf("  ten positions in three buckets: stride 2 kept %zu (0 4 9 | 1 5 | 7), stride 3 kept %zu (0 6 | 1 8 | 7), stride 1 all %zu\n",
              two.size(), three.size(), one.size());
  // Not vacuous: the stride took from more than one bucket.
  CHECK(two[0].boards != two[3].boards);
}

// ---- a position cut short ---------------------------------------------------------------------------

TEST(evalshare_a_position_cut_short_is_counted_apart_and_named) {
  Records r;
  // Planted: the second of three positions stopped.
  const std::vector<es::Position> ps = positions_with_boards(r, {10, 10, 60});
  es::Measurement m;
  m.on.push_back({planted(true, 1000, 400, 10, 7), planted(true, 5000, 100, 50, 40), planted(true, 2000, 500, 20, 15)});
  m.off.push_back({planted(false, 900, 0, 10, 7), planted(false, 5000, 0, 50, 40), planted(false, 1900, 0, 20, 15)});
  m.on[0][1].stopped = true;
  m.off[0][1].stopped = true;
  const es::Summary s = es::summarise(ps, m);
  CHECK(s.refusals.empty());
  CHECK_EQ(s.buckets[0].positions, std::size_t{1});
  CHECK_EQ(s.buckets[0].cut_short, std::size_t{1});
  CHECK_EQ(s.buckets[es::kAll].positions, std::size_t{2});
  CHECK_EQ(s.buckets[es::kAll].cut_short, std::size_t{1});
  CHECK_EQ(s.buckets[0].nodes, std::uint64_t{10});
  CHECK(near(s.buckets[0].share.median, 0.4));
  CHECK(near(s.buckets[es::kAll].share.median, 900.0 / 3000.0));
  REQUIRE(s.cut_short.size() == 1);
  CHECK(has(s.cut_short[0], "position 1 (" + ps[1].where + "): 10 boards, 50 nodes"));
  // Through the program, with a node limit that stops some searches and not others.
  const Ran ran = program(r, base(r, {"--nodes", "10"}));
  CHECK_EQ(ran.status, 0);
  const es::PositionSet set = es::read_positions(r.records, 1);
  fractal::SearchOptions o = es::search_options(es::read_settings(base(r, {"--nodes", "10"})));
  std::size_t stopped = 0;
  std::uint64_t whole_nodes = 0;
  for (const es::Position& p : set.positions) {
    const es::Run run = es::search_once(net1(), o, p.state, 1, false);
    if (run.stopped) {
      ++stopped;
      CHECK(has(ran.text, "  position ") && has(ran.text, " (" + p.where + "): "));
    } else {
      whole_nodes += run.counters.nodes;
    }
  }
  REQUIRE(stopped > 0);
  REQUIRE(stopped < set.positions.size());
  CHECK(has(ran.text, "cut short by the node limit: " + std::to_string(stopped) + "\n"));
  const std::vector<std::string> all = row_of(ran.text, "all");
  REQUIRE(all.size() >= 4);
  CHECK_EQ(all[1], std::to_string(set.positions.size() - stopped));
  CHECK_EQ(all[2], std::to_string(stopped));
  CHECK_EQ(all[3], std::to_string(whole_nodes));
  CHECK(has(ran.text, "node limit 10;"));
  // Every run planted stopped: the rows have no position searched whole, and print no figure.
  es::Seams stopped_all;
  stopped_all.on_run = [](es::Run& run, std::size_t, int, bool) { run.stopped = true; };
  const Ran none = program(r, base(r, {"--stride", "12"}), stopped_all);
  CHECK_EQ(none.status, 0);
  const std::vector<std::string> none_all = row_of(none.text, "all");
  REQUIRE_EQ(none_all.size(), std::size_t{17});
  CHECK_EQ(none_all[1], std::string("0"));
  CHECK_EQ(none_all[2], std::string("1"));
  for (std::size_t c = 5; c < none_all.size(); ++c) CHECK_EQ(none_all[c], std::string("-"));
  std::printf("  planted: 1 of 3 cut short, kept out of the share; the program at 10 nodes: %zu of %zu cut short and named, %s searched whole "
              "(%s nodes)\n",
              stopped, set.positions.size(), all[1].c_str(), all[3].c_str());
  // Not vacuous: the limit cut some and left others whole.
  CHECK(whole_nodes > 0);
}

// ---- the search the tool asks -------------------------------------------------------------------

TEST(evalshare_heuristics_and_switches_reach_the_search) {
  Records r;
  const fractal::SearchOptions none = es::search_options(es::read_settings(base(r, {"--heuristics", "off"})));
  fractal::SearchOptions want_none;
  want_none.set_heuristics(false);
  CHECK_EQ(es::options_text(none), es::options_text(want_none));
  const fractal::SearchOptions two = es::search_options(es::read_settings(base(r, {"--heuristics", "off", "--switches", "lmr,history"})));
  CHECK(two.lmr && two.history);
  CHECK(!two.killers && !two.reverse_futility && !two.null_move && !two.iir && !two.late_move_caps && !two.rank_pruning);
  CHECK(!two.branches_last_root && !two.branches_last_below && !two.neutral_landing && !two.neutral_optional && !two.root_mate_check);
  const fractal::SearchOptions half = es::search_options(es::read_settings(base(r, {"--heuristics", "off", "--switches", "branches_last_root"})));
  CHECK(half.branches_last_root && !half.branches_last_below && !half.neutral_landing && !half.neutral_optional && !half.history);
  const std::string every =
      "history,killers,reverse_futility,null_move,iir,late_move_caps,lmr,rank_pruning,branches_last_root,branches_last_below,neutral_landing,neutral_optional,"
      "root_mate_check";
  const fractal::SearchOptions all = es::search_options(es::read_settings(base(r, {"--heuristics", "off", "--switches", every})));
  CHECK(all.history && all.killers && all.reverse_futility && all.null_move && all.iir && all.late_move_caps && all.lmr && all.rank_pruning);
  CHECK(all.branches_last_root && all.branches_last_below && all.neutral_landing && all.neutral_optional && all.root_mate_check);
  CHECK_THROWS_AS(es::read_settings(base(r, {"--switches", "lmr,lmr"})), std::invalid_argument);
  CHECK_THROWS_AS(es::read_settings(base(r, {"--switches", "nonesuch"})), std::invalid_argument);
  CHECK_THROWS_AS(es::read_settings(base(r, {"--heuristics", "maybe"})), std::invalid_argument);
  // By the nodes: every switch off against every one on, at depth 2, summed over positions.
  const es::PositionSet set = es::read_positions(r.records, 1);
  const GameState& first = set.positions.front().state;  // the standard start, the only one --stride 12 keeps
  const std::uint64_t nodes_off = es::search_once(net1(), none, first, 2, false).counters.nodes;
  const std::uint64_t nodes_on = es::search_once(net1(), all, first, 2, false).counters.nodes;
  CHECK(nodes_off != nodes_on);
  // By the options printed and the program's nodes.
  fractal::SearchOptions held;
  es::Seams seams;
  seams.on_search = [&held](const fractal::Search& s) { held = s.options(); };
  const Ran on = program(r, base(r, {"--depth", "2", "--stride", "12", "--switches", every}), seams);
  CHECK_EQ(on.status, 0);
  CHECK(held.lmr && held.rank_pruning && held.null_move);
  CHECK(has(on.text, "the search holds: " + es::options_text(all) + "\n"));
  CHECK(has(on.text, "heuristics the search's own, on by --switches " + every + "\n"));
  const Ran off = program(r, base(r, {"--depth", "2", "--stride", "12", "--heuristics", "off", "--switches", "lmr"}), seams);
  CHECK_EQ(off.status, 0);
  CHECK(held.lmr && !held.history);
  CHECK(has(off.text, "heuristics off, on by --switches lmr\n"));
  const std::vector<std::string> row_on = row_of(on.text, "all");
  const Ran noneran = program(r, base(r, {"--depth", "2", "--stride", "12", "--heuristics", "off"}));
  const std::vector<std::string> row_none = row_of(noneran.text, "all");
  REQUIRE(row_on.size() >= 4 && row_none.size() >= 4);
  CHECK_EQ(row_on[3], std::to_string(nodes_on));
  CHECK_EQ(row_none[3], std::to_string(nodes_off));
  std::printf("  depth 2 from the standard start: %llu nodes with every switch off, %llu with every one on; the program printed both and "
              "the options the search held\n",
              static_cast<unsigned long long>(nodes_off), static_cast<unsigned long long>(nodes_on));
  // Not vacuous: the searches went below the root.
  CHECK(nodes_off > 20);
}

TEST(evalshare_path_reaches_the_searchs_evaluator) {
  Records r;
  const fractal::SearchOptions given = es::search_options(es::read_settings(base(r, {"--path", "scalar"})));
  REQUIRE(given.evaluator.path.has_value());
  CHECK(*given.evaluator.path == fractal::Path::Scalar);
  CHECK(!es::search_options(es::read_settings(base(r))).evaluator.path.has_value());
  CHECK_THROWS_AS(es::read_settings(base(r, {"--path", "nonesuch"})), std::invalid_argument);
  // Through the program: the options the search held, and the path its evaluator runs, as printed.
  fractal::SearchOptions held;
  es::Seams seams;
  seams.on_search = [&held](const fractal::Search& s) { held = s.options(); };
  const Ran ran = program(r, base(r, {"--stride", "12", "--path", "scalar"}), seams);
  CHECK_EQ(ran.status, 0);
  REQUIRE(held.evaluator.path.has_value());
  CHECK(*held.evaluator.path == fractal::Path::Scalar);
  CHECK(has(ran.text, "kernel path scalar (--path);"));
  CHECK(has(ran.text, "evaluator.path scalar,"));
  const Ran own = program(r, base(r, {"--stride", "12"}), seams);
  CHECK(!held.evaluator.path.has_value());
  CHECK(has(own.text, " (the search's own);"));
  std::printf("  --path scalar: in the options, as the search held them, and printed as the evaluator's path; without it, the search's own\n");
  // Not vacuous: both runs ran.
  CHECK(ran.status == 0 && own.status == 0);
}

TEST(evalshare_the_default_is_the_searchs_default) {
  Records r;
  const fractal::SearchOptions tool = es::search_options(es::read_settings(base(r)));
  const fractal::SearchOptions defaults{};
  CHECK_EQ(es::options_text(tool), es::options_text(defaults));
  fractal::SearchOptions held;
  int calls = 0;
  es::Seams seams;
  seams.on_search = [&held, &calls](const fractal::Search& s) {
    held = s.options();
    ++calls;
  };
  const Ran ran = program(r, base(r, {"--stride", "4"}), seams);
  CHECK_EQ(ran.status, 0);
  CHECK_EQ(calls, 1);
  CHECK_EQ(es::options_text(held), es::options_text(defaults));
  CHECK(has(ran.text, "the search holds: " + es::options_text(defaults) + "\n"));
  CHECK(has(ran.text, "node limit none;"));
  // The tool's search, node for node, is a default Search's.
  const es::PositionSet set = es::read_positions(r.records, 1);
  std::uint64_t nodes = 0;
  for (std::size_t i = 0; i < set.positions.size(); i += 4) {
    const es::Run run = es::search_once(net1(), tool, set.positions[i].state, 1, false);
    fractal::Search direct(net1(), fractal::SearchOptions{});
    const fractal::SearchOutcome out = direct.run(set.positions[i].state, 1);
    CHECK(run.counters == out.counters);
    CHECK(run.result == out.result);
    nodes += run.counters.nodes;
  }
  std::printf("  the tool's options equal SearchOptions{} (%zu characters of text), as the search held them; depth 1 node for node with a "
              "default Search: %llu nodes\n",
              es::options_text(defaults).size(), static_cast<unsigned long long>(nodes));
  // Not vacuous: the text names the fields, and the searches searched.
  CHECK(has(es::options_text(defaults), "eval_cache ") && has(es::options_text(defaults), "rank_pruning "));
  // The turn finder's settings and the q-nodes' generator budget are in it, each by its value.
  fractal::SearchOptions finder;
  finder.turn_finder = fractal::TurnFinderUse::BeforeDetector;
  finder.turn_finder_nodes = 12345;
  finder.turn_finder_conflicts = 678;
  finder.quiescence_generator_nodes = 91011;
  CHECK(has(es::options_text(finder), std::string(", turn_finder ") + fractal::turn_finder_use_name(finder.turn_finder) +
                                          ", turn_finder_nodes 12345, turn_finder_conflicts 678, quiescence_generator_nodes 91011, "));
  CHECK(nodes > 0);
}

// ---- the exit status --------------------------------------------------------------------------------

TEST(evalshare_the_exit_status) {
  CHECK_EQ(es::closing(0).status, 0);
  CHECK_EQ(es::closing(0).line, std::string("refusals: 0"));
  CHECK_EQ(es::closing(1).status, 1);
  CHECK_EQ(es::closing(7).status, 1);
  CHECK_EQ(es::closing(7).line, std::string("refusals: 7"));
  Records r;
  const int clean = program(r, base(r, {"--stride", "6"})).status;
  CHECK_EQ(clean, 0);
  // Errors: exit 2.
  const int no_depth = program(r, {"--records", r.records, "--no-pin"}).status;
  CHECK_EQ(no_depth, 2);
  CHECK_EQ(program(r, {"--depth", "1", "--no-pin"}).status, 2);
  CHECK_EQ(program(r, base(r, {"--bogus", "1"})).status, 2);
  CHECK_EQ(program(r, base(r, {"--depth", "0"})).status, 2);
  CHECK_EQ(program(r, base(r, {"--depth", std::to_string(fractal::kMaxPly)})).status, 2);  // past max_depth with quiescence on
  CHECK_EQ(program(r, {"--records", r.file("nowhere"), "--depth", "1", "--no-pin"}).status, 2);
  // A refusal: exit 1; --help: 0.
  es::Seams seams;
  seams.on_run = [](es::Run& run, std::size_t, int, bool timed) {
    if (timed) run.eval_ns = 0;
  };
  // (With the heuristics off, the root's mate check among them: it answers one of the two positions, a mate in one, with no
  // evaluation to time.)
  const Ran refused = program(r, base(r, {"--stride", "6", "--heuristics", "off"}), seams);
  CHECK_EQ(refused.status, 1);
  CHECK(has(refused.text, "refusals: 2\n"));
  CHECK_EQ(program(r, {"--help"}).status, 0);
  std::printf("  exit 0 clean, 1 on a refusal (timers that read nothing: %s), 2 on errors (no --depth, no --records, a bad option, depth 0, "
              "depth past the search's greatest, no directory)\n",
              refused.text.find("refusals: 2") != std::string::npos ? "2 refusals" : "?");
  // Not vacuous: the clean run did search.
  CHECK(clean == 0 && refused.status != clean);
}

// ---- the program's text -----------------------------------------------------------------------------

TEST(evalshare_the_program_prints_its_header_figures_and_a_stable_checksum) {
  Records r;
  const std::string json = r.file("share.json");
  const Ran a = program(r, base(r, {"--passes", "2", "--stride", "2", "--json", json}), {}, true);
  const Ran b = program(r, base(r, {"--passes", "1", "--stride", "2"}));
  CHECK_EQ(a.status, 0);
  CHECK_EQ(b.status, 0);
  CHECK(has(a.text, "records: " + r.records + ": 2 files, 2 replay to the end in parse mode, 12 distinct turn starts, 6 taken; stride 2\n"));
  CHECK(has(a.text, "net test:1; kernel path "));
  CHECK(has(a.text, "; depth 1; node limit none; heuristics the search's own\n"));
  CHECK(has(a.text, "2 passes, each position searched timed and untimed in each"));
  CHECK(has(a.text, "one thread, not pinned (--no-pin)"));
  CHECK(has(a.text, "fractal-evalshare: "));
  CHECK(has(a.text, "| <50 | 6 | 0 | "));
  CHECK(has(a.text, "| all | 6 | 0 | "));
  CHECK(a.text.find("| 50-99 |") == std::string::npos);
  const std::string lead = "checksum over (value, bound, proven, nodes, evaluations, stopped) of every position in order: ";
  const std::size_t at_a = a.text.find(lead);
  const std::size_t at_b = b.text.find(lead);
  REQUIRE(at_a != std::string::npos && at_b != std::string::npos);
  const std::string sum_a = a.text.substr(at_a + lead.size(), a.text.find('\n', at_a) - at_a - lead.size());
  const std::string sum_b = b.text.substr(at_b + lead.size(), b.text.find('\n', at_b) - at_b - lead.size());
  CHECK_EQ(sum_a, sum_b);
  std::ifstream in(json, std::ios::binary);
  const std::string j((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(has(j, "\"tool\": \"fractal-evalshare\""));
  CHECK(has(j, "\"checksum\": \"" + sum_a + "\""));
  CHECK(has(j, "\"name\": \"all\", \"positions\": 6"));
  std::printf("  6 positions, two passes with the net the program made and one with the suite's: checksum %s both times; the header, "
              "the table and the JSON\n",
              sum_a.c_str());
  // Not vacuous: a checksum was read.
  CHECK(!sum_a.empty());
}

TEST(evalshare_the_checksum_reads_each_of_its_six_fields) {
  Records r;
  const std::vector<es::Position> ps = positions_with_boards(r, {10, 10});
  es::Measurement m;
  m.on.push_back({planted(true, 1000, 400, 10, 7), planted(true, 1000, 400, 12, 9)});
  m.off.push_back({planted(false, 900, 0, 10, 7), planted(false, 900, 0, 12, 9)});
  const std::uint64_t clean = es::summarise(ps, m).checksum;
  CHECK_EQ(es::summarise(ps, m).checksum, clean);
  // Each field of the first pass's timed run, changed alone.
  std::size_t changed = 0;
  for (int field = 0; field < 6; ++field) {
    es::Measurement x = m;
    es::Run& run = x.on[0][1];
    switch (field) {
      case 0: run.result.value += 1; break;
      case 1: run.result.bound = fractal::Bound::Lower; break;
      case 2: run.result.proven = !run.result.proven; break;
      case 3: run.counters.nodes += 1; break;
      case 4: run.counters.evaluations += 1; break;
      default: run.stopped = !run.stopped; break;
    }
    const std::uint64_t c = es::summarise(ps, x).checksum;
    if (c != clean) ++changed;
    CHECK(c != clean);
  }
  CHECK_EQ(changed, std::size_t{6});
  // The times and an untimed run do not enter it.
  es::Measurement t = m;
  t.on[0][0].search_ns += 5;
  t.on[0][0].eval_ns += 5;
  t.off[0][1].search_ns += 5;
  CHECK_EQ(es::summarise(ps, t).checksum, clean);
  std::printf("  the checksum %llu changed by each of value, bound, proven, nodes, evaluations and stopped (%zu of 6), and not by the times\n",
              static_cast<unsigned long long>(clean), changed);
  // Not vacuous: a checksum other than FNV's offset.
  CHECK(clean != 0xCBF29CE484222325ull);
}

// The number after `"key": {"median": ` (or `"key": ` alone when `median` is false) in the JSON
// object that starts at the bucket called `name`; NaN when it is not there.
double json_figure(const std::string& j, const std::string& name, const std::string& key, const std::string& part) {
  const std::size_t at = j.find("{\"name\": \"" + name + "\"");
  if (at == std::string::npos) return std::nan("");
  const std::size_t end = j.find('}', j.find("\"share_less_clock\"", at));
  const std::size_t k = j.find("\"" + key + "\": {", at);
  if (k == std::string::npos || k > end) return std::nan("");
  const std::size_t v = j.find("\"" + part + "\": ", k);
  if (v == std::string::npos) return std::nan("");
  return std::strtod(j.c_str() + v + part.size() + 4, nullptr);
}

std::string percent(double x) {
  char text[32];
  std::snprintf(text, sizeof text, "%.1f%%", 100.0 * x);
  return text;
}

std::string seconds3(double x) {
  char text[32];
  std::snprintf(text, sizeof text, "%.3f", x);
  return text;
}

// The number after `"key": ` in the JSON object of the bucket called `name`; NaN when it is not
// there or is null.
double json_scalar(const std::string& j, const std::string& name, const std::string& key) {
  const std::size_t at = j.find("{\"name\": \"" + name + "\"");
  if (at == std::string::npos) return std::nan("");
  const std::size_t end = j.find("{\"name\": ", at + 1);
  const std::size_t k = j.find("\"" + key + "\": ", at);
  if (k == std::string::npos || k > end) return std::nan("");
  const char* v = j.c_str() + k + key.size() + 4;
  if (std::string_view(v).starts_with("null")) return std::nan("");
  return std::strtod(v, nullptr);
}

// The steady clock's read the header prints ("the steady clock's read here: X ns"); NaN if absent.
double header_clock_ns(const std::string& text) {
  const std::string lead = "the steady clock's read here: ";
  const std::size_t at = text.find(lead);
  return at == std::string::npos ? std::nan("") : std::strtod(text.c_str() + at + lead.size(), nullptr);
}

TEST(evalshare_the_table_and_the_json_show_summarises_figures) {
  Records r;
  // The program's runs with planted times, collected as the program made them: summarise of those
  // is what the table and the JSON must show.
  es::Measurement got;
  es::Seams seams;
  seams.on_run = [&got](es::Run& run, std::size_t position, int pass, bool timed) {
    if (pass < 0) return;  // the search before the passes, discarded
    // Evaluations planted large, so that five clock reads an evaluation is not 0.000 s.
    run.counters.evaluations = 1'000'000'000ull + position * 123'456'789ull;
    run.evaluator_evaluations = run.counters.evaluations;
    auto& ways = timed ? got.on : got.off;
    const std::size_t k = static_cast<std::size_t>(pass);
    while (ways.size() <= k) ways.emplace_back();
    const std::uint64_t p = static_cast<std::uint64_t>(pass);
    run.search_ns = timed ? 2'000'000'000ull : 1'800'000'000ull + p * 100'000'000ull;
    run.eval_ns = timed ? 800'000'000ull + p * 200'000'000ull : 0;
    if (ways[k].size() <= position) ways[k].resize(position + 1);
    ways[k][position] = run;
  };
  const std::string json = r.file("figures.json");
  const Ran ran = program(r, base(r, {"--stride", "4", "--passes", "2", "--json", json}), seams);
  REQUIRE_EQ(ran.status, 0);
  const es::PositionSet set = es::read_positions(r.records, 4);
  REQUIRE_EQ(got.on.size(), std::size_t{2});
  REQUIRE_EQ(got.on[1].size(), set.positions.size());
  const es::Summary s = es::summarise(set.positions, got);
  const es::BucketFigures& all = s.buckets[es::kAll];
  // By hand, over three positions: pass 1 share 0.4, cost 1/9, less 1/3; pass 2 share 0.5, cost
  // 1/19, less 9/19. The medians are the means of the two.
  CHECK(near(all.share.median, 0.45));
  CHECK(near(all.clock_cost.median, 0.5 * (1.0 / 9.0 + 1.0 / 19.0)));
  CHECK(near(all.share_less_clock.median, 0.5 * (1.0 / 3.0 + 9.0 / 19.0)));
  // The table: the cells of the row over all and of the bucket under 50.
  std::ifstream in(json, std::ios::binary);
  const std::string j((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  std::size_t cells = 0;
  for (const std::size_t b : {std::size_t{0}, es::kAll}) {
    const es::BucketFigures& f = s.buckets[b];
    const std::vector<std::string> row = row_of(ran.text, es::kBucketNames[b]);
    REQUIRE(row.size() >= 16);
    CHECK_EQ(row[6], seconds3(f.search_s.median));
    CHECK_EQ(row[7], seconds3(f.untimed_s.median));
    CHECK_EQ(row[8], seconds3(f.eval_s.median));
    CHECK_EQ(row[9], percent(f.share.median));
    CHECK_EQ(row[10], percent(f.share.lowest));
    CHECK_EQ(row[11], percent(f.share.highest));
    CHECK_EQ(row[12], percent(f.clock_cost.median));
    CHECK_EQ(row[13], percent(f.clock_cost.lowest));
    CHECK_EQ(row[14], percent(f.clock_cost.highest));
    CHECK_EQ(row[15], percent(f.share_less_clock.median));
    cells += 10;
    // The JSON, to its ten digits.
    const std::string name = es::kBucketNames[b];
    const auto close_to = [](double a, double want) { return std::fabs(a - want) <= 1e-8 * (1.0 + std::fabs(want)); };
    CHECK(close_to(json_figure(j, name, "share", "median"), f.share.median));
    CHECK(close_to(json_figure(j, name, "share", "lowest"), f.share.lowest));
    CHECK(close_to(json_figure(j, name, "share", "highest"), f.share.highest));
    CHECK(close_to(json_figure(j, name, "clock_cost", "median"), f.clock_cost.median));
    CHECK(close_to(json_figure(j, name, "share_less_clock", "median"), f.share_less_clock.median));
    CHECK(close_to(json_figure(j, name, "search_s", "median"), f.search_s.median));
    CHECK(close_to(json_figure(j, name, "untimed_s", "median"), f.untimed_s.median));
    CHECK(close_to(json_figure(j, name, "eval_s", "median"), f.eval_s.median));
  }
  // Five clock reads an evaluation: 5 x the header's read x the row's evaluations, in seconds, to
  // the places printed; and the JSON's read and figure the same.
  const double x = header_clock_ns(ran.text);
  REQUIRE(!std::isnan(x) && x > 0);
  CHECK(std::fabs(std::strtod(j.c_str() + j.find("\"clock_read_ns\": ") + 17, nullptr) - x) <= 1e-9 * x);
  double five_all = 0;
  for (const std::size_t b : {std::size_t{0}, es::kAll}) {
    const es::BucketFigures& f = s.buckets[b];
    const std::vector<std::string> row = row_of(ran.text, es::kBucketNames[b]);
    REQUIRE(row.size() == 17);
    CHECK_EQ(row[4], std::to_string(f.evaluations));
    const double want = 5.0 * x * static_cast<double>(f.evaluations) * 1e-9;
    CHECK_EQ(row[16], seconds3(want));
    const double in_json = json_scalar(j, es::kBucketNames[b], "five_reads_s");
    CHECK(std::fabs(in_json - want) <= 1e-8 * want);
    if (b == es::kAll) five_all = want;
  }
  const std::vector<std::string> all_row = row_of(ran.text, "all");
  REQUIRE(all_row.size() >= 10);
  CHECK_EQ(all_row[9], std::string("45.0%"));
  std::printf("  planted times through the program: the table's %zu cells and the JSON's figures of the bucket under 50 and over all are "
              "summarise's (share %s, clock's cost %s, less the clock %s); five reads of %.1f ns over %llu evaluations: %s s\n",
              cells, percent(all.share.median).c_str(), percent(all.clock_cost.median).c_str(), percent(all.share_less_clock.median).c_str(), x,
              static_cast<unsigned long long>(all.evaluations), seconds3(five_all).c_str());
  // Not vacuous: the five reads' cell is not 0.
  CHECK(five_all >= 1.0);
  // Not vacuous: the three figures differ from one another, so one printed for another shows.
  CHECK(percent(all.share.median) != percent(all.share_less_clock.median));
  CHECK(percent(all.share.median) != percent(all.clock_cost.median));
  CHECK(percent(all.clock_cost.median) != percent(all.share_less_clock.median));
}

// ---- the stride of a record whose boards pass 50 -------------------------------------------------

// One game of the standard board on one timeline: each side's knight goes out and back, thirty
// turns. Every move adds a board to the timeline (the rulebook: a move on the present board makes
// the next board), so the turn starts' board counts climb by one a turn start and pass 50 with no
// time travel; no two turn starts are the same position, for their board counts differ.
struct KnightRecords {
  fractal_test::OwnDir dir{"fractal-test-evalshare-knights"};
  std::string records;
  KnightRecords() {
    std::ofstream out(dir.path() / "knights.5dpgn");
    out << "[Board \"Standard - Turn Zero\"]\n[Mode \"5D\"]\n";
    for (int turn = 1; turn <= 30; ++turn) out << turn << (turn % 2 == 1 ? ". Nf3 / Nf6\n" : ". Ng1 / Ng8\n");
    records = dir.path().string();
  }
};

std::size_t turn_start_of(const std::string& where) {
  const std::string lead = " turn start ";
  return static_cast<std::size_t>(std::stoul(where.substr(where.find(lead) + lead.size())));
}

TEST(evalshare_read_positions_strides_each_bucket_of_a_long_record) {
  KnightRecords k;
  const es::PositionSet one = es::read_positions(k.records, 1);
  CHECK_EQ(one.files, std::size_t{1});
  CHECK_EQ(one.replayed, std::size_t{1});
  // Thirty turns of two moves: 60 moves, 61 turn starts, all distinct.
  REQUIRE_EQ(one.distinct, std::size_t{61});
  REQUIRE_EQ(one.positions.size(), std::size_t{61});
  // The record order, from the names: turn start 0, 1, ..., 60 of the one record.
  std::vector<es::Position> order = one.positions;
  std::sort(order.begin(), order.end(), [](const es::Position& a, const es::Position& b) { return turn_start_of(a.where) < turn_start_of(b.where); });
  for (std::size_t t = 0; t < order.size(); ++t) CHECK_EQ(turn_start_of(order[t].where), t);
  // The boards climb by one a turn start.
  for (std::size_t t = 1; t < order.size(); ++t) CHECK_EQ(order[t].boards, order[t - 1].boards + 1);
  std::size_t under = 0, over = 0;
  for (const es::Position& p : order) (p.boards < 50 ? under : over) += 1;
  REQUIRE(under > 0 && over > 0);
  std::size_t compared = 0, differ = 0;
  for (const std::size_t stride : {std::size_t{2}, std::size_t{5}, std::size_t{7}}) {
    const es::PositionSet got = es::read_positions(k.records, stride);
    CHECK_EQ(got.distinct, std::size_t{61});
    const std::vector<es::Position> want = es::stride_by_bucket(order, stride);
    REQUIRE_EQ(got.positions.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
      CHECK_EQ(got.positions[i].where, want[i].where);
      CHECK_EQ(got.positions[i].boards, want[i].boards);
    }
    // A stride over the whole record order keeps another list.
    std::vector<std::string> flat;
    for (std::size_t i = 0; i < order.size(); i += stride) flat.push_back(order[i].where);
    std::vector<std::string> names;
    for (const es::Position& p : want) names.push_back(p.where);
    if (std::multiset<std::string>(flat.begin(), flat.end()) != std::multiset<std::string>(names.begin(), names.end())) ++differ;
    ++compared;
  }
  // By hand, a stride of 5: the turn zero board and the first board make 2 boards at turn start 0,
  // so turn starts 0 to 47 are under 50 boards and 48 to 60 from 50. Kept: 0, 5, ..., 45, then 48,
  // 53, 58. A stride over the whole record order would keep 50, 55, 60 after 45.
  CHECK_EQ(order.front().boards, std::size_t{2});
  CHECK_EQ(under, std::size_t{48});
  const es::PositionSet five = es::read_positions(k.records, 5);
  const std::vector<std::size_t> want5 = {0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 48, 53, 58};
  REQUIRE_EQ(five.positions.size(), want5.size());
  for (std::size_t i = 0; i < want5.size(); ++i) CHECK_EQ(turn_start_of(five.positions[i].where), want5[i]);
  std::printf("  one record of 61 turn starts, %zu under 50 boards (%zu to %zu boards) and %zu from 50: read_positions at strides 2, 5 "
              "and 7 equal stride_by_bucket of the record order, which a stride over the record order is not at %zu of %zu\n",
              under, order.front().boards, order.back().boards, over, differ, compared);
  // Not vacuous: the strides differ from a stride over the whole record order.
  CHECK(differ >= 2);
}

// ---- the order of the runs ----------------------------------------------------------------------

TEST(evalshare_the_runs_alternate_and_a_first_search_is_discarded) {
  Records r;
  std::vector<std::tuple<std::size_t, int, bool>> calls;
  std::vector<std::uint64_t> nodes;
  std::size_t made_as_said = 0;
  es::Seams seams;
  seams.on_run = [&calls, &nodes, &made_as_said](es::Run& run, std::size_t position, int pass, bool timed) {
    calls.emplace_back(position, pass, timed);
    nodes.push_back(run.counters.nodes);
    if (run.timed == timed && (timed || run.eval_ns == 0)) ++made_as_said;
    if (pass < 0) {  // planted into the discarded search: it must change nothing
      run.counters.nodes += 1000;
      run.result.value += 1;
    }
  };
  const Ran planted_run = program(r, base(r, {"--stride", "6", "--passes", "2"}), seams);
  const Ran plain = program(r, base(r, {"--stride", "6"}));  // the checksum is the first pass's
  CHECK_EQ(planted_run.status, 0);
  CHECK(has(planted_run.text, "refusals: 0\n"));
  const std::string lead = "checksum over (value, bound, proven, nodes, evaluations, stopped) of every position in order: ";
  const std::size_t at_a = planted_run.text.find(lead);
  const std::size_t at_b = plain.text.find(lead);
  REQUIRE(at_a != std::string::npos && at_b != std::string::npos);
  CHECK_EQ(planted_run.text.substr(at_a, planted_run.text.find('\n', at_a) - at_a), plain.text.substr(at_b, plain.text.find('\n', at_b) - at_b));
  // By hand: the discarded search of position 0 first; then, of two positions and two passes,
  // timed first where position + pass is even.
  using C = std::tuple<std::size_t, int, bool>;
  const std::vector<C> want = {C{0, -1, false}, C{0, 0, true}, C{0, 0, false}, C{1, 0, false}, C{1, 0, true},
                               C{0, 1, false},  C{0, 1, true}, C{1, 1, true},  C{1, 1, false}};
  REQUIRE_EQ(calls.size(), want.size());
  std::size_t same = 0;
  for (std::size_t i = 0; i < want.size(); ++i) {
    CHECK(calls[i] == want[i]);
    if (calls[i] == want[i]) ++same;
  }
  // Each run made the way the seam was told, the discarded one untimed; and the discarded search is
  // position 0's search: its nodes are those of position 0's runs, not position 1's.
  CHECK_EQ(made_as_said, want.size());
  CHECK_EQ(nodes[0], nodes[1]);
  CHECK_EQ(nodes[0], nodes[2]);
  CHECK(nodes[3] != nodes[1]);
  std::printf("  %zu runs through the seam, %zu in the order written by hand: the discarded search first, then timed and untimed "
              "alternating by position and pass; a planted change to the discarded search refused nothing and moved no checksum\n",
              calls.size(), same);
  // Not vacuous: both orders were met.
  CHECK(std::get<2>(calls[1]) != std::get<2>(calls[3]));
}

// ---- the clock's read ---------------------------------------------------------------------------

TEST(evalshare_the_clock_read_is_the_time_over_the_reads) {
  // A clock that moves 7 ns at every read: a read before, 1,000 reads, a read after, so 1,001 steps
  // of 7 ns between the first and the last, over 1,000 reads.
  std::size_t reads = 0;
  const auto planted_clock = [&reads] {
    ++reads;
    return std::chrono::steady_clock::time_point(std::chrono::nanoseconds(7 * static_cast<std::int64_t>(reads)));
  };
  const double ns = es::clock_read_ns_of(planted_clock, 1000);
  CHECK_EQ(reads, std::size_t{1002});
  CHECK(near(ns, 7007.0 / 1000.0));
  reads = 0;
  CHECK(near(es::clock_read_ns_of(planted_clock, 1), 14.0));
  CHECK_EQ(reads, std::size_t{3});
  reads = 0;
  CHECK_EQ(es::clock_read_ns_of(planted_clock, 0), 0.0);
  CHECK_EQ(reads, std::size_t{0});
  std::printf("  a planted clock of 7 ns a read: %.3f ns a read over 1,000 reads (1,002 reads made), 14 over one, 0 for none\n", ns);
  // Not vacuous: the planted clock was read.
  CHECK(ns > 7.0);
}

}  // namespace

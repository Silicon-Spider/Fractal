// Scratch prototype (not part of Fractal): what leaves each head, kept from evaluation to evaluation (switch `lines`,
// t5d/reuse.hpp). For src/evaluator.cpp alone.
//
// An evaluation adds up, for every head, the rows of the relations that leave its board. Take one colour's pieces on a head
// and one side - down the timelines, along the head's own, or up. The rows those walks give are a PART. A part depends on two
// things only: those pieces, and what stood at the places the walks read. From one evaluation to the next few parts differ.
// So each is kept, added up, in a table: found by the pieces, where their head is and the side; and used again only where the
// places it read hold now what they held then.
//
// WHAT A PLACE HOLDS, for a walk: a board, or none; and whether the board is its timeline's latest, since a defence counts
// only onto a latest board. A side that is not to move on a latest board reads it again one half-turn later. The place a walk
// stopped at is among the places read, whether or not a board stands there (relscan::Reads). What a walk reads next follows
// from what it has read so far. So where every place read holds the same, a new scan would read the same places and find the
// same rows, and no evaluation comes out different.
//
// NUMBERS. Nothing here is trusted to a hash. A board gets a number, and so do each colour's pieces on it. A number is given
// once, so one number means equal boards, or the same pieces of one colour on the same squares. (Equal boards may come to have
// two numbers. Then a part that could have served is not found, and is scanned.) Where the numbers come from:
//  - A head's, and its two colours': by its entry in the evaluator's cache of boards, which compares all of a board before
//    it says that it knows it (spec 8.3). A board whose record is built from another's takes over the number of a colour
//    whose pieces are the same on both. (`cached` holds these numbers beside the cache: its entries stay as they are without
//    the switch.)
//  - An older board's: from the timeline that stood in this one's place at the last evaluation with the same side to move.
//    Most of its boards are the same objects. That timeline is held until then, so nothing else can have its address, or its
//    boards'. The rest are looked up in the cache, or get a new number.
//
// WHOLE HEADS. In a position of several timelines, often no timeline that a head's walks looked at holds anything else than at
// the last evaluation with the same side to move. Then what leaves the head in all is used again, and the table is not asked
// for its six parts.
//
// WHAT IS HELD of a position: its timelines, of the last evaluation with each side to move. drop() lets go of them, and of
// everything kept.
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <xmmintrin.h>

#include "fractal/evaluator.hpp"
#include "relscan.hpp"
#include "t5d/multiverse.hpp"
#include "t5d/state.hpp"
#include "t5d/zobrist.hpp"

// How many numbers are given before all are taken back and everything is dropped: they are kept in 32 bits. Small in a test's
// build (tools/reuse/facts_hunt.cpp).
#ifndef FRACTAL_KEPT_SETS
#define FRACTAL_KEPT_SETS 256
#endif
#ifndef FRACTAL_KEPT_NUMBERS
#define FRACTAL_KEPT_NUMBERS (1U << 30)
#endif

namespace fractal {

struct Evaluator::KeptLines {
  // Whether a position of so many timelines is served. With fewer than four, looking things up costs as much as the walks it
  // saves (timed inside searches: an evaluation takes 1.02 to 1.08 of its time at two timelines, 1.00 to 1.01 at three, 0.95 to
  // 1.01 at four, 0.83 to 0.86 at eight to eleven). With very many, a position is read whole each time, to bound the memory.
  static constexpr bool serves(std::size_t timelines) noexcept { return timelines >= 4 && timelines <= 512; }
  // From how many timelines on whole heads are kept too: with fewer, a change is seldom out of a head's sight.
  static constexpr std::size_t kWhole = 6;
  // The table: sets of eight parts. The same pieces' walks may be there several times, each with what it read: a search goes to
  // and fro between siblings, and what stood at those places comes back. Behind the table is room, made as it is needed, for a
  // position's parts whose whole set holds other parts of the same position; those are not found again.
  static constexpr std::size_t kWays = 8;
  static constexpr std::size_t kSets = FRACTAL_KEPT_SETS;
  static_assert(std::has_single_bit(kSets));
  // The most places a part can have read and be found again. (One in 200 read more, at most, in the samples of REPORT.md.)
  static constexpr std::size_t kPlaces = 25;

  struct alignas(64) Part {
    std::uint32_t pieces = 0;     // the number of the pieces whose walks they are; 0: no part
    std::int32_t timeline = 0;    // where their head is, and the half-turn they are read at. (Neither has a say in the rows:
    std::int32_t half_turn = 0;   // they keep apart parts of the same pieces that are both in use.)
    std::int8_t side = 0;
    bool takes_royal = false;     // one of its captures takes a royal
    std::uint16_t reach = 0;      // how many timelines away the walks looked
    relscan::Reads reads;
    std::array<std::uint16_t, 2> rows{};          // its live rows, in White's view and in Black's
    std::array<std::uint32_t, kPlaces> holds{};   // what the places read held, in each_place's order
  };
  static_assert(sizeof(Part) == 128);
  // What is asked of a set first, for all its parts at once.
  struct Set {
    std::array<std::uint64_t, kWays> used{};  // the evaluation that last used each
    std::array<std::uint32_t, kWays> tag{};   // from the hash that found the set: a part with another is another's
  };
  // Rows added up, 16-bit wrapping: White's view, then Black's. As wide as a row of the net's piece table, so that the kernel
  // which adds those rows adds these.
  struct alignas(64) Sums {
    std::array<std::int16_t, 2 * kRelationWidth> at{};
  };
  static_assert(2 * kRelationWidth == kAccumulatorWidth && sizeof(Sums) == 2 * kAccumulatorWidth);

  // What leaves one head in all.
  struct Head {
    std::array<std::int32_t, 7> terms{};  // the rows of `sums` it is the sum of: the bias (row 0), then its parts'
    std::size_t count = 1;
    std::array<std::int32_t, 2> rows{};   // its live rows in each view
    std::array<bool, 2> royal{};          // a royal of that colour is attacked
    bool whole = false;                   // its sum is made, in `totals`
  };
  // The same kept from the last evaluation with the same side to move.
  struct Whole {
    std::uint64_t evaluation = 0;  // the one it last served
    std::array<std::int32_t, 2> rows{};
    std::array<bool, 2> royal{};
    std::uint16_t reach = 0;  // how many timelines away its walks looked
    std::uint16_t parts = 0;  // how many parts it is the sum of
  };
  // A timeline as the last evaluation with the same side to move had it, if it had one there.
  struct Line {
    t5d::TimelineRef timeline;
    std::vector<std::uint32_t> holds;  // what its places hold (below), its first board's first; then the place past its latest
    std::uint64_t evaluation = 0;
  };
  struct Last {
    std::uint64_t evaluation = 0;  // the last that kept whole heads; 0: none
    int lowest = 0;                // the timelines it had
    int highest = 0;
  };

  std::vector<Set> sets = std::vector<Set>(kSets);
  std::vector<Part> parts = std::vector<Part>(kWays * kSets);
  std::vector<Sums> sums = std::vector<Sums>(1 + kWays * kSets);  // the bias, then part i's at i + 1
  std::array<std::vector<Line>, 2> lines;                         // by the side to move and place(timeline)
  std::array<std::vector<Whole>, 2> wholes;
  std::array<std::vector<Sums>, 2> totals;  // the whole heads' sums, the bias included
  std::array<Last, 2> last;
  std::uint64_t evaluation = 0;
  std::uint64_t dropped = 0;  // the last evaluation before everything was
  std::uint64_t rules = 0;    // what everything was read under (t5d::RuleOptions::encode),
  t5d::BoardSize size;        // and the boards' size

  // A board's numbers; 0: none given yet.
  struct Numbers {
    std::uint32_t board = 0;
    std::array<std::uint32_t, 2> pieces{};  // White's on it, and Black's
  };
  std::vector<Numbers> cached;  // those of the boards in the evaluator's cache, by the place of their entry
  std::uint32_t given = 0;      // how many were given

  // The position being evaluated: from begin() to the end of the evaluation.
  std::vector<Numbers> met;  // the heads'
  struct Column {
    const t5d::Timeline* timeline = nullptr;
    const std::uint32_t* holds = nullptr;
    std::size_t boards = 0;
    int first = 0;  // half-turn
  };
  std::vector<Column> columns;       // a timeline each
  std::vector<std::size_t> changed;  // [i]: how many of the first i are not as at the last evaluation with this side to move
  int lowest = 0;
  std::size_t mover = 0;
  std::vector<Head> heads;
  std::size_t spare = 0;  // how much of the room behind the table is taken
  struct Scanned {
    std::size_t part = 0;
    std::uint32_t pieces = 0;  // the part's once its sum is made: an evaluation cut short leaves no part without one
  };
  std::vector<Scanned> scanned;                   // the parts it had to scan
  std::array<std::vector<std::int32_t>, 2> rows;  // their rows in each view, part after part
  std::vector<std::size_t> renewed;               // the heads to be kept whole from now on

  // For a cache of so many entries.
  explicit KeptLines(std::size_t entries) : cached(entries) {}

  // From here on nothing kept so far is found, and nothing of any position is held.
  void drop() noexcept {
    dropped = evaluation;
    last = {};
    for (std::vector<Line>& side : lines) {
      for (Line& l : side) l.timeline.reset();
    }
  }

  // Before an evaluation of `s`: what was read under other rules, or on boards of another size, no longer counts.
  void begin(const t5d::GameState& s, std::uint64_t under) {
    const bool out = given > FRACTAL_KEPT_NUMBERS;
    if (rules != under || !(s.multiverse().board_size() == size) || out) {
      drop();
      rules = under;
      size = s.multiverse().board_size();
    }
    if (out) {
      std::fill(cached.begin(), cached.end(), Numbers{});
      given = 0;
    }
    met.resize(static_cast<std::size_t>(s.multiverse().timeline_count()));
  }

  // A number: a new one where there was none.
  std::uint32_t give(std::uint32_t& number) noexcept {
    if (number == 0) number = ++given;
    return number;
  }
  // Head i has this entry of the cache.
  void meet(std::size_t i, std::size_t entry) noexcept {
    Numbers& n = cached[entry];
    met[i] = Numbers{give(n.board), {give(n.pieces[0]), give(n.pieces[1])}};
  }

  // Where a timeline's entries are: 0, -1, 1, -2, 2, ... so that none moves when timelines are added at either end.
  static constexpr std::size_t place(int timeline) noexcept {
    return static_cast<std::size_t>(timeline >= 0 ? 2 * timeline : -2 * timeline - 1);
  }

  // What a place holds, as one number: twice the board's, and one more for a timeline's latest board; 0 for no board.
  static constexpr std::uint32_t kLatest = 1;

  // Makes `l` the timeline `t`, whose head has the number `head`. Whether every place holds what it held. `other` is the same
  // timeline as the last evaluation with the other side to move had it. number(board): an older board's.
  template <class Number>
  static bool renew(Line& l, const Line& other, const t5d::TimelineRef& t, std::uint32_t head, const Number& number) {
    const t5d::TimelineRef had = std::move(l.timeline);  // (should room run out below, `l` stands for no timeline)
    l.timeline.reset();
    constexpr std::size_t kBlock = t5d::BoardSequence::kChunkSize;
    const t5d::BoardSequence& boards = t->boards();
    // The boards of `x`, where they stand in the same places.
    const auto boards_of = [&](const t5d::TimelineRef& x) {
      return x && x->first_half_turn() == t->first_half_turn() ? &x->boards() : nullptr;
    };
    const t5d::BoardSequence* const old = boards_of(had);
    const std::size_t old_size = old != nullptr ? old->size() : 0;
    const std::size_t n = boards.size();
    bool same = n == old_size;
    l.holds.resize(n + 1);
    if (old_size > 0 && old_size <= n) l.holds[old_size - 1] &= ~kLatest;
    for (std::size_t i = 0; i + 1 < n;) {
      if (i < old_size) {
        // The same block of boards in both, or the same board.
        if (i % kBlock == 0 && &(*old)[i] == &boards[i]) {
          i += kBlock;
          continue;
        }
        if ((*old)[i] == boards[i]) {
          ++i;
          continue;
        }
      }
      const t5d::BoardSequence* const others = boards_of(other.timeline);
      const bool known = others != nullptr && i < others->size() && (*others)[i] == boards[i];
      const std::uint32_t is = known ? other.holds[i] & ~kLatest : 2 * number(*boards[i]);
      same = same && l.holds[i] == is;
      l.holds[i] = is;
      ++i;
    }
    same = same && l.holds[n - 1] == 2 * head;
    l.holds[n - 1] = 2 * head + kLatest;
    l.holds[n] = FRACTAL_KEPT_FAULT == 2 ? 0 : l.holds[n - 1];
    l.timeline = t;
    return same;
  }

  // Calls f(what it holds) for each place that a part's walks read, always in the same order, while f says true. The part is
  // head i's; `passed`: a latest board is read again one half-turn later.
  template <class F>
  bool each_place(const relscan::Reads& r, std::size_t i, int half_turn, int side, bool passed, const F& f) const {
    const auto at = [&](int away, int turns) -> std::uint32_t {
      const std::size_t k = i + static_cast<std::size_t>(away * side);  // (below the lowest: past the end)
      if (k >= columns.size()) return 0;
      const Column& c = columns[k];
      const auto n = static_cast<std::size_t>(half_turn + 2 * turns - c.first);  // (before the first: past the end)
      return n < c.boards + (passed ? 1U : 0U) ? c.holds[n] : 0;
    };
    for (int dt = -1; dt <= 1; ++dt) {
      for (int n = 1; n <= int{r.walk[static_cast<std::size_t>(dt + 1)]}; ++n) {
        if (!f(at(n, n * dt))) return false;
      }
    }
    return !r.leaps || (f(at(1, -2)) && f(at(1, 2)) && f(at(2, -1)) && f(at(2, 1)));
  }

  // Takes a scan's live rows, fetching each from the table ahead of its sum.
  struct TakeRows {
    std::vector<std::int32_t>& white;
    std::vector<std::int32_t>& black;
    const std::int8_t* table;
    void operator()(std::size_t, bool, std::int32_t w, std::int32_t b) const {
      if (w >= 0) take(white, w);
      if (b >= 0) take(black, b);
    }
    void take(std::vector<std::int32_t>& list, std::int32_t row) const {
      list.push_back(row);
      const char* at = reinterpret_cast<const char*>(table + static_cast<std::size_t>(row) * static_cast<std::size_t>(kRelationWidth));
      _mm_prefetch(at, _MM_HINT_T0);
      _mm_prefetch(at + 64, _MM_HINT_T0);
    }
  };

  // Finds what leaves each head of the turn start `s`, or scans what it does not find (`every`: scans everything all the same)
  // and leaves the rows for add_up(). `scan` has begun on `s`, and every head was met. number(board): an older board's.
  // Returns how many parts it found.
  template <class Number>
  std::uint64_t read(const t5d::GameState& s, relscan::Scan& scan, const NetParams& p, bool every, const Number& number) {
    const t5d::Multiverse& mv = s.multiverse();
    const auto count = static_cast<std::size_t>(mv.timeline_count());
    ++evaluation;
    spare = 0;
    scanned.clear();
    renewed.clear();
    rows[0].clear();
    rows[1].clear();
    mover = static_cast<std::size_t>(t5d::index_of(s.to_move()));
    lowest = mv.min_timeline();
    const std::size_t places = std::max(place(lowest), place(mv.max_timeline())) + 1;
    for (std::vector<Line>& side : lines) {
      if (side.size() < places) side.resize(places);
    }

    // Its timelines, and which of them are as they were.
    const bool whole = count >= kWhole;
    const Last then = whole ? last[mover] : Last{};
    columns.resize(count);
    changed.resize(count + 1);
    changed[0] = 0;
    for (std::size_t i = 0; i < count; ++i) {
      const t5d::TimelineRef& t = mv.timelines()[i];
      const std::size_t at = place(lowest + static_cast<int>(i));
      Line& l = lines[mover][at];
      const bool same = (l.timeline == t || renew(l, lines[1 - mover][at], t, met[i].board, number)) && l.evaluation == then.evaluation;
      l.evaluation = evaluation;
      changed[i + 1] = changed[i] + (same ? 0U : 1U);
      columns[i] = Column{t.get(), l.holds.data(), t->boards().size(), t->first_half_turn()};
    }
    const bool same_lowest = then.lowest == lowest;
    const bool same_highest = then.highest == mv.max_timeline();
    if (whole) {
      if (wholes[mover].size() < places) {  // (`wholes` last: should room run out at `totals`, the next call asks again)
        totals[mover].resize(places);
        wholes[mover].resize(places);
      }
      last[mover] = Last{evaluation, lowest, mv.max_timeline()};
    }

    std::uint64_t found = 0;
    heads.assign(count, Head{});
    TakeRows take{rows[0], rows[1], p.relation.data()};
    for (std::size_t i = 0; i < count; ++i) {
      const int timeline = lowest + static_cast<int>(i);
      Head& h = heads[i];
      if (whole) {
        Whole& w = wholes[mover][place(timeline)];
        // Nothing within reach has changed, nor come or gone past either end.
        const bool below = i >= w.reach;
        const bool above = i + w.reach < count;
        if (w.evaluation == then.evaluation && then.evaluation != 0 && !every && (below || same_lowest) && (above || same_highest) &&
            changed[above ? i + w.reach + 1 : count] == changed[below ? i - w.reach : 0]) {
          w.evaluation = evaluation;
          h.rows = w.rows;
          h.royal = w.royal;
          h.whole = true;
          found += w.parts;
          continue;
        }
      }
      std::uint16_t reach = 1;  // whether a timeline stands next to it at all
      std::uint16_t asked = 0;
      const Column& c = columns[i];
      const int latest = c.first + static_cast<int>(c.boards) - 1;
      const t5d::Board& board = *c.timeline->head();
      for (const t5d::Colour colour : {t5d::Colour::White, t5d::Colour::Black}) {
        if (board.pieces(colour) == 0) continue;
        // Where it is as the colour reads it: a half-turn later where the other side is to move.
        const bool here = t5d::to_move_at(latest) == colour;
        const int half_turn = latest + (here ? 0 : 1);
        const bool passed = !(here && colour == s.to_move());
        const std::uint32_t pieces = met[i].pieces[static_cast<std::size_t>(t5d::index_of(colour))];
        for (int side = -1; side <= 1; ++side) {
          // Nothing leaves towards a side with no timeline, or along one with no board a turn before.
          if (side == 0 ? half_turn - 2 < c.first : i + static_cast<std::size_t>(side) >= count) continue;
          const std::size_t at = find(pieces, i, half_turn, side, passed, every);
          Part& q = parts[at];
          ++asked;
          if (q.pieces == 0) {
            const std::array<std::size_t, 2> had = {rows[0].size(), rows[1].size()};
            relscan::NoFacts none;
            std::array<bool, 2> royal{};
            scan.head<relscan::Walks::OneSide>(*c.timeline, colour, none, royal, take, side);
            q.timeline = timeline;
            q.half_turn = half_turn;
            q.side = static_cast<std::int8_t>(side);
            q.reads = scan.reads();
            std::size_t n = 0;
            each_place(q.reads, i, half_turn, side, passed, [&](std::uint32_t holds) {
              if (n < kPlaces) q.holds[n] = holds;
              ++n;
              return true;
            });
            for (std::size_t v = 0; v < 2; ++v) q.rows[v] = static_cast<std::uint16_t>(rows[v].size() - had[v]);
            const std::array<std::uint16_t, 3>& walk = q.reads.walk;
            q.reach = side == 0 ? std::uint16_t{0} : std::max({walk[0], walk[1], walk[2]});  // (a knight's walk[1] is 2, as far as it leaps)
            q.takes_royal = royal[0] || royal[1];
            scanned.push_back({at, n <= kPlaces ? pieces : 0});
          } else {
            ++found;
          }
          reach = std::max(reach, q.reach);
          if (q.takes_royal) h.royal[colour == t5d::Colour::White ? 1 : 0] = true;
          if (q.rows[0] == 0 && q.rows[1] == 0) continue;
          h.rows[0] += q.rows[0];
          h.rows[1] += q.rows[1];
          h.terms[h.count++] = static_cast<std::int32_t>(at + 1);
        }
      }
      if (whole) {
        wholes[mover][place(timeline)] = Whole{0, h.rows, h.royal, reach, asked};
        renewed.push_back(i);
      }
    }
    return found;
  }

  // Where a part of `pieces` on head i towards `side` is that read what stands there now; otherwise where to put it, with no
  // pieces: the place of the part of its set longest unused, else (all are of this very evaluation) the room behind. Marked as
  // used.
  std::size_t find(std::uint32_t pieces, std::size_t i, int half_turn, int side, bool passed, bool every) {
    const int timeline = lowest + static_cast<int>(i);
    const std::uint64_t where = (std::uint64_t{static_cast<std::uint32_t>(timeline)} << 32) | static_cast<std::uint32_t>(half_turn);
    const std::uint64_t mixed = t5d::zobrist::mr_round(t5d::zobrist::mr_round(pieces, where), static_cast<std::uint64_t>(side + 2));
    const std::size_t set = static_cast<std::size_t>(mixed >> (64 - std::bit_width(kSets - 1)));
    const auto tag = static_cast<std::uint32_t>(mixed);
    Set& all = sets[set];
    std::size_t oldest = 0;
    for (std::size_t w = 0; w < kWays; ++w) {
      if (all.tag[w] == tag && all.used[w] > dropped && !every) {
        Part& q = parts[set * kWays + w];
        if (q.pieces == pieces && q.timeline == timeline && q.half_turn == half_turn && q.side == side) {
          const std::uint32_t* held = q.holds.data();
          if (each_place(q.reads, i, half_turn, side, passed, [&](std::uint32_t holds) { return holds == *held++; })) {
            all.used[w] = evaluation;
            return set * kWays + w;
          }
        }
      }
      if (all.used[w] < all.used[oldest]) oldest = w;
    }
    std::size_t to = set * kWays + oldest;
    if (all.used[oldest] == evaluation) {
      to = kWays * kSets + spare++;
      if (to == parts.size()) {
        // (`parts` last: should room run out half way, the next call goes on from there)
        if (sums.size() == to + 1) sums.emplace_back();
        parts.emplace_back();
      }
    } else {
      all.tag[oldest] = tag;
      all.used[oldest] = evaluation;
    }
    parts[to].pieces = 0;
    return to;
  }

  // The sums of the parts and of the whole heads that read() did not find.
  void add_up(const Kernels& kernels, const NetParams& p) noexcept {
    constexpr auto kWidth = static_cast<std::size_t>(kRelationWidth);
    std::copy(p.relation_bias.begin(), p.relation_bias.end(), sums[0].at.begin());
    std::copy(p.relation_bias.begin(), p.relation_bias.end(), sums[0].at.begin() + kRelationWidth);
    std::array<std::size_t, 2> from{};
    for (const Scanned& i : scanned) {
      Part& q = parts[i.part];
      std::array<std::int16_t, 2 * kRelationWidth>& sum = sums[i.part + 1].at;
      sum.fill(0);
      for (std::size_t v = 0; v < 2; ++v) {
        kernels.relation_add(sum.data() + v * kWidth, p.relation.data(), rows[v].data() + from[v], q.rows[v]);
        from[v] += q.rows[v];
      }
      q.pieces = i.pieces;
    }
    for (const std::size_t i : renewed) {
      Head& h = heads[i];
      const std::size_t at = place(lowest + static_cast<int>(i));
      Sums& total = totals[mover][at];
      total = sums[0];
      kernels.piece_update(total.at.data(), sums[0].at.data(), h.terms.data() + 1, h.count - 1, nullptr, 0);
      h.whole = true;
      wholes[mover][at].evaluation = evaluation;
    }
  }

  // Adds the bias and what leaves head i to `both`, its two views' sums one after the other.
  void add(const Kernels& kernels, std::size_t i, std::int16_t* both) const noexcept {
    const Head& h = heads[i];
    constexpr std::int32_t kFirst = 0;
    if (h.whole) {
      kernels.piece_update(both, totals[mover][place(lowest + static_cast<int>(i))].at.data(), &kFirst, 1, nullptr, 0);
    } else {
      kernels.piece_update(both, sums[0].at.data(), h.terms.data(), h.count, nullptr, 0);
    }
  }
};

}  // namespace fractal

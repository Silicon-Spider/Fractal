// Fractal - src/turn_clauses.cpp
//
// The clause search (include/fractal/turn_clauses.hpp, which says what it does, why, and where
// its rules come from). New code written for Fractal from that note and the rules engine's public
// headers.
//
// THE PIECES. An OPTION is one thing a board can do: be left, or take a move. Options stand in
// GROUPS, one for each playable board of the mover's and one for the new timeline a turn may make;
// a group takes exactly one of its options. A jump between two playable boards is an option of
// both groups, and a move that makes a timeline is an option of its source board's group and of the
// new timeline's. A CLAUSE is a list of literals, "option v is taken" or "option v is not taken",
// one of which must hold.
//
// THE LOOP. Take the open board most often to blame, give it an option, and follow what the groups
// and the clauses then force. When they force a contradiction, work out which choices led to it,
// write that down as a new clause and go back to where the clause first says something new. When
// every group has its option, play the turn: it is legal, or its royal captures are new clauses.

#include "fractal/turn_clauses.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

#include "t5d/board.hpp"
#include "t5d/check.hpp"
#include "t5d/multiverse.hpp"

namespace fractal {

namespace {

using t5d::Board;
using t5d::BoardRef;
using t5d::GameState;
using t5d::Move;
using t5d::Piece;

constexpr std::size_t at(int i) noexcept { return static_cast<std::size_t>(i); }

// Literals: option v taken is 2v, not taken is 2v + 1.
constexpr int taken(int v) noexcept { return 2 * v; }
constexpr int refused(int v) noexcept { return 2 * v + 1; }
constexpr int option_of(int literal) noexcept { return literal >> 1; }

/// Captures read from one failed turn, at most: each is a clause.
constexpr std::size_t kCapturesRead = 64;
/// Dead ends before the first restart; the later ones follow the Luby sequence times this.
constexpr std::uint64_t kRestart = 64;

/// The Luby sequence 1 1 2 1 1 2 4 ..., from i = 1.
std::uint64_t luby(std::uint64_t i) noexcept {
  std::uint64_t power = 1;
  while (2 * power - 1 < i) power *= 2;
  return 2 * power - 1 == i ? power : luby(i - (power - 1));
}

/// How often each of a list of things was to blame. What one blame adds grows with `fade`, so that old
/// blame counts for less; once a count passes 2^60 all of them are scaled down. They only order the
/// choices: no answer rests on them.
struct Blame {
  std::vector<std::uint64_t> of;
  std::uint64_t step = 1024;

  void add(int i) noexcept {
    if ((of[at(i)] += step) >> 60 == 0) return;
    for (std::uint64_t& each : of) each >>= 40;
    step = std::max<std::uint64_t>(step >> 40, 1024);
  }
  void fade(std::uint64_t part) noexcept { step += step / part; }
};

class ClauseSearch {
 public:
  ClauseSearch(const GameState& turn_start, t5d::MoveList& moves) : start_(turn_start), moves_(moves) { build(); }

  ClauseAnswer run(std::uint64_t max_conflicts);

 private:
  enum class Kind : std::uint8_t { Leave = 0, Physical, Jump, NewTimeline };
  struct Option {
    Kind kind = Kind::Leave;
    int group = 0;     // the board it is an option of
    int other = -1;    // a jump's target board, or the new timeline's group
    int move = -1;     // index into moves_
    BoardRef board = nullptr;   // what it puts at the end of the group's timeline; none when left
    BoardRef beside = nullptr;  // ... and of the other group's
    int beside_turn = 0;  // the new timeline's half-turn
  };
  struct Group {
    int new_turn = 0;  // the half-turn of the board a move makes there
    bool mandatory = false;
    std::vector<int> options;
    int choice = -1;   // the option taken, or -1
    int last = -1;     // the option it took last, taken again when it can be
  };
  /// A board that is due (GameState::mandatory) at the turn start and not once the option is played, or the
  /// other way about.
  struct DueChange {
    int option = 0;
    int group = 0;
  };
  /// Why a literal holds: a clause, or the option that fills its group; neither for a choice. What a
  /// contradiction breaks: a clause, or a group that two options fill.
  struct Reason {
    int clause = -1;
    int rival = -1;
    int second = -1;
  };
  struct Need {
    int square = 0;
    Piece piece;
    bool board = true;  // false: no board stands there
  };
  /// A capture as a clause, and the groups it runs through.
  struct Lesson {
    std::vector<int> literals;
    std::vector<int> groups;
  };

  void build();
  void add_obligations(const std::vector<DueChange>& changes);
  int group_at(int timeline) const noexcept {
    const auto it = std::lower_bound(boards_.begin(), boards_.end(), timeline);
    return it != boards_.end() && *it == timeline ? static_cast<int>(it - boards_.begin()) : -1;
  }
  int new_group() const noexcept { return static_cast<int>(boards_.size()); }

  int value(int literal) const noexcept {  // 1 holds, 0 fails, -1 open
    const signed char v = value_[at(option_of(literal))];
    return v < 0 ? -1 : ((literal & 1) != 0 ? 1 - v : v);
  }
  int level() const noexcept { return static_cast<int>(level_starts_.size()); }

  void add_clause(std::vector<int> literals);
  int store(std::vector<int> literals);
  void assume(int literal, Reason why);
  bool propagate(Reason& broken);
  void learn(Reason broken);
  void go_back(int to);
  int choose() const;
  void fade() noexcept {
    group_blame_.fade(16);
    option_blame_.fade(64);
  }

  enum class Played { Legal, Failed, GaveUp };
  Played play(std::vector<Move>& turn);
  Lesson lesson_of(const GameState& after, const t5d::RoyalCapture& capture) const;

  const GameState& start_;
  t5d::MoveList& moves_;
  std::vector<int> boards_;  // the mover's playable timelines, ascending
  std::vector<Option> options_;
  std::vector<Group> groups_;
  std::vector<std::vector<int>> clauses_;
  std::vector<std::vector<int>> watching_;  // by literal: the clauses watching it
  std::vector<signed char> value_;          // by option: 1 taken, 0 refused, -1 open
  std::vector<int> option_level_;
  std::vector<Reason> reason_;
  Blame group_blame_;
  Blame option_blame_;
  std::vector<char> seen_;
  std::vector<int> trail_;
  std::vector<std::size_t> level_starts_;
  std::size_t next_ = 0;  // the first literal of the trail not yet followed up
  bool exhausted_ = false;
};

void ClauseSearch::build() {
  boards_ = start_.playable_timelines();
  groups_.resize(boards_.size() + 1);
  for (std::size_t g = 0; g < boards_.size(); ++g) {
    groups_[g].new_turn = start_.multiverse().timeline(boards_[g])->last_half_turn() + 1;
    groups_[g].mandatory = start_.mandatory(boards_[g]);
  }
  const auto add_option = [this](Option o) {
    const int v = static_cast<int>(options_.size());
    groups_[at(o.group)].options.push_back(v);
    if (o.other >= 0) groups_[at(o.other)].options.push_back(v);
    options_.push_back(std::move(o));
  };
  // The first options, in the groups' order: every board left, and no new timeline.
  for (int g = 0; g <= new_group(); ++g) add_option(Option{.group = g});

  t5d::generate_moves(start_, moves_);
  std::vector<DueChange> changes;
  for (std::size_t i = 0; i < moves_.size(); ++i) {
    const Move& m = moves_[i];
    GameState after = start_;
    after.apply(m);
    const t5d::Multiverse& mv = after.multiverse();
    Option o{.group = group_at(m.from_timeline), .move = static_cast<int>(i)};
    o.board = mv.timeline(m.from_timeline)->head();
    if (m.branching()) {
      o.kind = Kind::NewTimeline;
      o.other = new_group();
      const int made = mv.max_timeline() != start_.multiverse().max_timeline() ? mv.max_timeline() : mv.min_timeline();
      o.beside = mv.timeline(made)->head();
      o.beside_turn = mv.timeline(made)->last_half_turn();
    } else {
      o.kind = m.physical() ? Kind::Physical : Kind::Jump;
      if (o.kind == Kind::Jump) {
        o.other = group_at(m.to_timeline);
        o.beside = mv.timeline(m.to_timeline)->head();
      }
    }
    // Which boards are due once it is played: asked for each that it leaves alone. (And for a new timeline's own
    // source: that board's clause then has a literal it does not need, as the recorded dead ends have it.)
    for (int g = 0; g < new_group(); ++g) {
      if (o.kind != Kind::NewTimeline && (g == o.group || g == o.other)) continue;
      if (after.mandatory(boards_[at(g)]) != groups_[at(g)].mandatory) {
        changes.push_back({static_cast<int>(options_.size()), g});
      }
    }
    add_option(std::move(o));
  }

  const std::size_t n = options_.size();
  value_.assign(n, -1);
  option_level_.assign(n, 0);
  reason_.assign(n, Reason{});
  group_blame_.of.assign(groups_.size(), 0);
  option_blame_.of.assign(n, 0);
  seen_.assign(n, 0);
  watching_.assign(2 * n, {});
  for (const Group& g : groups_) {
    std::vector<int> one_of;
    one_of.reserve(g.options.size());
    for (const int v : g.options) one_of.push_back(taken(v));
    add_clause(std::move(one_of));
  }
  add_obligations(changes);
}

// A mandatory board is moved on, or a move elsewhere frees it; and a move may make further boards
// mandatory. Under the default rules only a new timeline does either, but that is GameState::mandatory's
// to say, asked of the state each move leaves (build).
void ClauseSearch::add_obligations(const std::vector<DueChange>& changes) {
  std::vector<std::vector<int>> freed_by(boards_.size());
  for (const auto& [v, g] : changes) {
    if (groups_[at(g)].mandatory) {
      freed_by[at(g)].push_back(taken(v));
    } else {
      add_clause({refused(v), refused(g)});
    }
  }
  for (int g = 0; g < new_group(); ++g) {
    if (!groups_[at(g)].mandatory) continue;
    std::vector<int> literals = std::move(freed_by[at(g)]);
    literals.push_back(refused(g));  // option g is "board g left"
    add_clause(std::move(literals));
  }
}

// Adds a clause with no choice standing. A clause already settled by what holds for good is dropped
// or shortened; an empty one means nothing is left to try.
void ClauseSearch::add_clause(std::vector<int> literals) {
  if (exhausted_) return;
  std::sort(literals.begin(), literals.end());
  literals.erase(std::unique(literals.begin(), literals.end()), literals.end());
  std::vector<int> open;
  for (const int l : literals) {
    if (value(l) == 1) return;
    if (value(l) < 0) open.push_back(l);
  }
  if (open.empty()) {
    exhausted_ = true;
  } else if (open.size() == 1) {
    assume(open[0], Reason{});
    Reason broken;
    exhausted_ = !propagate(broken);
  } else {
    store(std::move(open));
  }
}

int ClauseSearch::store(std::vector<int> literals) {
  const int id = static_cast<int>(clauses_.size());
  watching_[at(literals[0])].push_back(id);
  watching_[at(literals[1])].push_back(id);
  clauses_.push_back(std::move(literals));
  return id;
}

void ClauseSearch::assume(int literal, Reason why) {
  const std::size_t v = at(option_of(literal));
  value_[v] = (literal & 1) != 0 ? 0 : 1;
  option_level_[v] = level();
  reason_[v] = why;
  trail_.push_back(literal);
}

// Follows up every literal of the trail. False when a clause fails or a group has two options:
// `broken` says which.
bool ClauseSearch::propagate(Reason& broken) {
  while (next_ < trail_.size()) {
    const int literal = trail_[next_++];
    const int v = option_of(literal);
    if ((literal & 1) == 0) {  // taken: its groups' other options are refused
      for (const int g : {options_[at(v)].group, options_[at(v)].other}) {
        if (g < 0) continue;
        groups_[at(g)].choice = v;
        groups_[at(g)].last = v;
        for (const int u : groups_[at(g)].options) {
          if (u == v || value_[at(u)] == 0) continue;
          if (value_[at(u)] == 1) {
            broken = Reason{.rival = v, .second = u};
            return false;
          }
          assume(refused(u), Reason{.rival = v});
        }
      }
    }
    // The clauses watching the literal that has just failed look for another to watch.
    const int failed = literal ^ 1;
    std::vector<int>& watching = watching_[at(failed)];
    std::size_t kept = 0;
    for (std::size_t i = 0; i < watching.size(); ++i) {
      const int id = watching[i];
      std::vector<int>& c = clauses_[at(id)];
      if (c[0] == failed) std::swap(c[0], c[1]);
      if (value(c[0]) != 1) {
        std::size_t k = 2;
        while (k < c.size() && value(c[k]) == 0) ++k;
        if (k < c.size()) {
          std::swap(c[1], c[k]);
          watching_[at(c[1])].push_back(id);
          continue;
        }
      }
      watching[kept++] = id;
      if (value(c[0]) == 0) {
        for (++i; i < watching.size(); ++i) watching[kept++] = watching[i];
        watching.resize(kept);
        broken = Reason{.clause = id};
        return false;
      }
      if (value(c[0]) < 0) assume(c[0], Reason{.clause = id});
    }
    watching.resize(kept);
  }
  return true;
}

void ClauseSearch::go_back(int to) {
  if (level() <= to) return;
  const std::size_t keep = level_starts_[at(to)];
  while (trail_.size() > keep) {
    const int literal = trail_.back();
    const int v = option_of(literal);
    trail_.pop_back();
    value_[at(v)] = -1;
    if ((literal & 1) != 0) continue;
    for (const int g : {options_[at(v)].group, options_[at(v)].other}) {
      if (g >= 0 && groups_[at(g)].choice == v) groups_[at(g)].choice = -1;
    }
  }
  level_starts_.resize(at(to));
  next_ = trail_.size();
}

// The clause a contradiction teaches: resolve backwards along the trail from what broke until one
// literal of the present level is left (the first such point), then go back to the highest level
// among the others, where that literal follows.
void ClauseSearch::learn(Reason broken) {
  std::vector<int> learnt(1, 0);
  std::vector<int> blamed;  // groups already blamed for this conflict
  int open = 0;
  const auto look_at = [&](int literal) {  // a literal that fails now
    const int v = option_of(literal);
    if (seen_[at(v)] != 0 || option_level_[at(v)] == 0) return;
    seen_[at(v)] = 1;
    for (const int g : {options_[at(v)].group, options_[at(v)].other}) {
      if (g >= 0 && std::find(blamed.begin(), blamed.end(), g) == blamed.end()) {
        blamed.push_back(g);
        group_blame_.add(g);
      }
    }
    if (value_[at(v)] == 1) option_blame_.add(v);
    if (option_level_[at(v)] == level()) {
      ++open;
    } else {
      learnt.push_back(literal);
    }
  };
  const auto look_at_all = [&](Reason why, int except) {
    if (why.clause >= 0) {
      for (const int l : clauses_[at(why.clause)]) {
        if (l != except) look_at(l);
      }
    } else {
      look_at(refused(why.rival));
      if (why.second >= 0) look_at(refused(why.second));
    }
  };
  look_at_all(broken, -1);
  std::size_t i = trail_.size();
  int literal = 0;
  while (true) {
    do {
      literal = trail_[--i];
    } while (seen_[at(option_of(literal))] == 0);
    seen_[at(option_of(literal))] = 0;
    if (--open == 0) break;
    look_at_all(reason_[at(option_of(literal))], literal);
  }
  learnt[0] = literal ^ 1;

  // "v is taken" adds nothing beside "its rival is not taken" when the rival is why v is refused.
  std::vector<int> clause(1, learnt[0]);
  for (std::size_t k = 1; k < learnt.size(); ++k) {
    const Reason why = reason_[at(option_of(learnt[k]))];
    const bool implied = (learnt[k] & 1) == 0 && why.rival >= 0 && seen_[at(why.rival)] != 0;
    if (!implied) clause.push_back(learnt[k]);
  }
  for (std::size_t k = 1; k < learnt.size(); ++k) seen_[at(option_of(learnt[k]))] = 0;

  fade();
  if (clause.size() == 1) {
    go_back(0);
    assume(clause[0], Reason{});
    return;
  }
  std::size_t highest = 1;
  for (std::size_t k = 2; k < clause.size(); ++k) {
    if (option_level_[at(option_of(clause[k]))] > option_level_[at(option_of(clause[highest]))]) highest = k;
  }
  std::swap(clause[1], clause[highest]);
  go_back(option_level_[at(option_of(clause[1]))]);
  const int first = clause[0];
  assume(first, Reason{.clause = store(std::move(clause))});
}

// The next choice: the open board most to blame, a mandatory one before another, and for it the
// option it took last or else the one least to blame, simple ones first. -1 when none is open. (The
// new timeline's group never needs a choice: with every board decided its own clause settles it.)
int ClauseSearch::choose() const {
  int board = -1;
  for (int g = 0; g < new_group(); ++g) {
    if (groups_[at(g)].choice >= 0) continue;
    const std::uint64_t blame = group_blame_.of[at(g)];
    const std::uint64_t most = board < 0 ? 0 : group_blame_.of[at(board)];
    if (board < 0 || blame > most || (blame == most && groups_[at(g)].mandatory && !groups_[at(board)].mandatory)) board = g;
  }
  if (board < 0) return -1;
  const Group& b = groups_[at(board)];
  if (b.last >= 0 && value_[at(b.last)] < 0) return b.last;
  int best = -1;
  std::uint64_t least = std::numeric_limits<std::uint64_t>::max();
  for (const int v : b.options) {
    if (value_[at(v)] >= 0) continue;
    const std::uint64_t cost = option_blame_.of[at(v)] + option_blame_.step / 64 * static_cast<std::uint64_t>(options_[at(v)].kind);
    if (cost < least) {
      least = cost;
      best = v;
    }
  }
  return best;
}

// What a capture teaches. For each board of this turn that it runs through, the options that would
// leave the same pieces on its squares keep the capture alive; one of those boards must take another.
// No group: the capture rests on no board of this turn, nothing this search chooses stops it, and its empty
// clause ends the search.
// A place may have no board (a slide crosses such places under sliders_cross_void, Q18): then an
// option that puts none there keeps it.
ClauseSearch::Lesson ClauseSearch::lesson_of(const GameState& after, const t5d::RoyalCapture& capture) const {
  Lesson lesson;
  std::vector<std::vector<Need>> needs;  // beside lesson.groups
  for (const t5d::CapturePlace& p : t5d::capture_places(capture)) {
    int g = group_at(p.timeline);
    if (g >= 0 && p.half_turn != groups_[at(g)].new_turn) continue;  // a board that stood before the turn
    if (g < 0) {
      if (start_.multiverse().timeline(p.timeline) != nullptr) continue;
      g = new_group();
    }
    const auto known = std::find(lesson.groups.begin(), lesson.groups.end(), g);
    const std::size_t i = static_cast<std::size_t>(known - lesson.groups.begin());
    if (known == lesson.groups.end()) {
      lesson.groups.push_back(g);
      needs.emplace_back();
    }
    const Board* const there = after.multiverse().board_at(p.timeline, p.half_turn);
    needs[i].push_back(Need{p.square, there != nullptr ? there->at(p.square).as_moved() : Piece{}, there != nullptr});
  }
  for (std::size_t i = 0; i < needs.size(); ++i) {
    const Group& g = groups_[at(lesson.groups[i])];
    const bool made = lesson.groups[i] == new_group();
    const int turn = options_[at(g.choice)].beside_turn;
    for (const int v : g.options) {
      const Option& o = options_[at(v)];
      const Board* const b = (o.group == lesson.groups[i] ? o.board : o.beside).get();
      const auto keeps = [b](const Need& n) { return b != nullptr ? n.board && b->at(n.square).as_moved() == n.piece : !n.board; };
      const bool same = (!made || o.beside_turn == turn) && std::all_of(needs[i].begin(), needs[i].end(), keeps);
      if (!same) lesson.literals.push_back(taken(v));
    }
  }
  return lesson;
}

// Plays the turn chosen on a copy. Legal: `turn` has its moves. Failed: its captures are clauses now,
// and no choice stands. GaveUp: the state machine did not take it as planned.
ClauseSearch::Played ClauseSearch::play(std::vector<Move>& turn) {
  turn.clear();
  int creation = -1;
  for (int g = 0; g < new_group(); ++g) {
    const Option& o = options_[at(groups_[at(g)].choice)];
    if (o.kind == Kind::NewTimeline) {
      creation = o.move;
    } else if (o.move >= 0 && o.group == g) {
      turn.push_back(moves_[at(o.move)]);
    }
  }
  if (creation >= 0) turn.push_back(moves_[at(creation)]);
  GameState after = start_;
  for (const Move& m : turn) {
    if (!after.may_move()) return Played::GaveUp;
    after.apply(m);
  }
  const t5d::SubmitStatus status = after.submission_status();
  if (status == t5d::SubmitStatus::ObligationsUnmet) return Played::GaveUp;
  if (status != t5d::SubmitStatus::Unsafe) return Played::Legal;

  std::vector<Lesson> lessons;
  t5d::for_each_royal_capture(after.multiverse(), after.rules(), t5d::opposite(start_.to_move()), after.inactive_timelines(),
                              [&](const t5d::RoyalCapture& c) {
                                lessons.push_back(lesson_of(after, c));
                                return lessons.size() == kCapturesRead;
                              });
  if (lessons.empty()) return Played::GaveUp;
  for (const Lesson& lesson : lessons) {
    for (const int g : lesson.groups) {
      group_blame_.add(g);
      option_blame_.add(groups_[at(g)].choice);
    }
  }
  fade();
  go_back(0);
  for (Lesson& lesson : lessons) add_clause(std::move(lesson.literals));
  return Played::Failed;
}

ClauseAnswer ClauseSearch::run(std::uint64_t max_conflicts) {
  ClauseAnswer answer;
  std::uint64_t restarts = 0;
  std::uint64_t since_restart = 0;
  std::vector<Move> turn;
  while (!exhausted_) {
    if (answer.conflicts + answer.played >= max_conflicts) {
      answer.stopped = true;
      return answer;
    }
    Reason broken;
    if (!propagate(broken)) {
      if (level() == 0) break;
      ++answer.conflicts;
      learn(broken);
    } else if (since_restart >= kRestart * luby(restarts + 1)) {
      since_restart = 0;
      ++restarts;
      go_back(0);
      continue;
    } else if (const int v = choose(); v >= 0) {
      level_starts_.push_back(trail_.size());
      assume(taken(v), Reason{});
      continue;
    } else {
      ++answer.played;
      const Played result = play(turn);
      if (result == Played::Legal) answer.turn = std::move(turn);
      if (result != Played::Failed) return answer;
    }
    ++since_restart;
  }
  return answer;
}

}  // namespace

ClauseAnswer find_turn_by_clauses(const GameState& turn_start, std::uint64_t max_conflicts, t5d::MoveList& scratch) {
  if (turn_start.obligations_met()) throw std::invalid_argument("find_turn_by_clauses: the state is not a turn start");
  return ClauseSearch(turn_start, scratch).run(max_conflicts);
}

}  // namespace fractal

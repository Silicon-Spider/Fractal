// The checked build of the reuse switches of group "node" (a prototype, 31 December 2026): -DT5D_REUSE_CHECK, which
// tools/reuse/node_check.sh builds apart, in build/check. No other build holds any of this.
//
// `list` and `notest` save a question by trusting an answer the program has already, and `lent` trusts that no two living
// generators hold the same tables. A checked build asks the question all the same, at every generator and every play, and
// stops the program at the first difference (abort: the search takes an exception for a generator's failure and goes on).
// It counts what it asked, by kind, so that a check that never met a castling can be told from one that did, and prints
// the counts to stderr when the program ends.
#ifndef T5D_REUSE_CHECK_HPP
#define T5D_REUSE_CHECK_HPP

// A statement of the checked build alone.
#ifdef T5D_REUSE_CHECK
#define T5D_CHECKED(...) __VA_ARGS__
#else
#define T5D_CHECKED(...)
#endif

#ifdef T5D_REUSE_CHECK

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>

namespace t5d::reuse {

[[noreturn]] inline void check_failed(const char* what) {
  std::fprintf(stderr, "reuse check FAILED: %s\n", what);
  std::fflush(stderr);
  std::abort();
}

struct Checks {
  using Count = std::atomic<std::uint64_t>;
  // The space of a search as it is built.
  Count built{0};       // searches whose space was built, the detector's included
  Count lists{0};       // ... from a list handed over, held against append_moves_of's own, move by move
  Count list_boards{0};
  Count list_moves{0};
  Count floors{0};      // ... with options left out
  Count left_out{0};    // the moves below the floor
  // Plays asked only J6's question, is_pseudo_legal asked beside it; by the move's kind, and how many both refused.
  Count plays{0};
  Count refused{0};
  Count castlings{0}, en_passants{0}, promotions{0}, double_steps{0}, captures{0};
  Count jumps{0};       // onto another playable board
  Count branches{0};    // onto a history board of the turn's start
  Count twins{0}, twins_refused{0};  // onto a board played earlier in the turn (J6); not played yet: refused
  Count tested{0};      // plays is_pseudo_legal alone was asked about, as without the switch
  // Points taken up again after their cap with the placements that had failed, and how many those were; the plays on the way
  // back to a pause orders4 added, which the budget is not charged for.
  Count kept_points{0}, kept_placements{0}, plays_uncharged{0};
  // The tables of the per-thread pool.
  Count lent{0}, given_back{0};

  /// The sets of tables living searches hold.
  void hold(const void* tables) {
    const std::lock_guard<std::mutex> lock(mutex);
    ++lent;
    if (!held.insert(tables).second) check_failed("two living searches hold the same tables");
  }
  void release(const void* tables) {
    const std::lock_guard<std::mutex> lock(mutex);
    ++given_back;
    if (held.erase(tables) != 1) check_failed("tables given back that no search held");
  }

  void print() const {
    const auto n = [](const Count& c) { return static_cast<unsigned long long>(c.load()); };
    std::fprintf(stderr,
                 "reuse check: built %llu lists %llu list_boards %llu list_moves %llu floors %llu left_out %llu | plays %llu refused %llu castlings %llu "
                 "en_passants %llu promotions %llu double_steps %llu captures %llu jumps %llu branches %llu twins %llu twins_refused %llu tested %llu | "
                 "kept_points %llu kept_placements %llu plays_uncharged %llu | lent %llu given_back %llu\n",
                 n(built), n(lists), n(list_boards), n(list_moves), n(floors), n(left_out), n(plays), n(refused), n(castlings), n(en_passants), n(promotions),
                 n(double_steps), n(captures), n(jumps), n(branches), n(twins), n(twins_refused), n(tested), n(kept_points), n(kept_placements), n(plays_uncharged),
                 n(lent), n(given_back));
  }
  ~Checks() { print(); }

 private:
  std::mutex mutex;
  std::set<const void*> held;
};

inline Checks checks;

}  // namespace t5d::reuse

#endif

#endif

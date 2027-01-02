// Scratch prototype (not part of Fractal): switches and counters for the
// "whole-space store of causes" added to a private copy of the generator.
#ifndef FRACTAL_SCRATCH_PROTO_HPP
#define FRACTAL_SCRATCH_PROTO_HPP

#include <cstddef>
#include <cstdint>

namespace t5d::proto {

struct Options {
  bool on = false;      // keep every cause for the whole space, and consult it before judging
  bool seed = false;    // the standing attacks stored before the first box
  bool unit = false;    // narrow each box by the store (all but one axis inside: the last loses them)
  bool loss = false;    // best-first: the bound lowered by what the violated causes must cost
  bool orders = false;  // decide the creation orders in closed form and by failed placements
  bool slots = false;     // causes that name a place in the creation order
  bool early = false;     // ... and the half-turn before which some board must create
  bool range = false;     // a box carries the least and most timelines its turns create
  bool level = false;     // a jump's score shared between its two boards
  bool calm_best = false;  // the same in the best-first generator (it lost: see the write-up)
  bool redo = false;      // a box looks again only at the boards that changed
  std::uint64_t rank_after = 32;  // ... and its boards' best options are kept from box to box once this many were taken
  bool calm = false;    // between equal options, the one named by fewest causes
  int pick = 1;         // which violated cause splits the box: 0 the first, 1 the fewest options left
  std::size_t most = 50000;  // causes kept
  int usable = 24;      // usable captures read at a failed point (the copied code's 24)
};

struct Counters {
  std::uint64_t boxes = 0;       // boxes popped
  std::uint64_t dead = 0;        // boxes the narrowing emptied
  std::uint64_t direct = 0;      // boxes split by a stored cause, no point judged
  std::uint64_t judged = 0;      // points judged
  std::uint64_t learned = 0;     // causes stored
  std::uint64_t seeded = 0;      // ... of them from the standing attacks
  std::uint64_t repeated = 0;    // a cause found again (old mode: the best region of a failed point)
  std::uint64_t distinct = 0;    // old mode: distinct regions found
  std::uint64_t requeued = 0;    // boxes queued again with a lower bound
  std::uint64_t unit_cuts = 0;   // axes narrowed by the store
  std::uint64_t cause_axes = 0;  // summed axes of the causes stored
  std::uint64_t one_axis = 0;    // causes of one axis
  std::uint64_t two_axis = 0;    // causes of two axes
  std::uint64_t many_axis = 0;   // causes of five axes or more
  std::uint64_t legal = 0;       // legal points
  std::uint64_t unrealised = 0;  // points no order plays
  std::uint64_t by_order = 0;    // failed points with no usable capture
  std::uint64_t abstract_nodes = 0;  // nodes charged for the abstract check's steps
  std::uint64_t plays = 0;       // moves played while realising points
  std::uint64_t orders = 0;      // finished creation orders tested for royal safety
  std::uint64_t points = 0;      // points handed to the judge
  std::uint64_t branches = 0;    // timelines those points create, summed
  std::uint64_t most_branches = 0;
  std::uint64_t closed = 0;      // points the closed form refused
  std::uint64_t nogoods = 0;     // placements that failed
  std::uint64_t order_cuts = 0;  // placements not played
  std::uint64_t slotted = 0;     // causes naming a place
  std::uint64_t slot_cuts = 0;   // ... and what they took off a box
  std::uint64_t matched = 0;     // points whose creations share too few places
  std::uint64_t leaves = 0;      // creation orders walked to their end
  std::uint64_t unmet = 0;       // ... with the obligations unmet
  std::uint64_t branch_tries = 0;  // branching moves tried in an order
  std::uint64_t points_passing = 0;  // points that leave a mandatory board
  std::uint64_t chained = 0;     // branches off a board another branch plays, summed
  std::uint64_t carried = 0;     // failures read from the store that hold (t5d/failures.hpp)
};

extern Options options;
extern Counters counters;
/// Old mode only: count how often a failed point's region was found before.
extern bool watch_repeats;

}  // namespace t5d::proto

#endif

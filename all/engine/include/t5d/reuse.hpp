// Prototype switches for the second round on carrying work between positions (31 December 2026).
//
// One place for every switch, so that builds made apart can be merged and one program can hold several sets in turn.
// Only the switches are global. Whatever is carried from one position to another belongs to the object that carries it
// (a Search, an Evaluator, a TurnGenerator), never to a global or a thread: a program may keep one Search for each set and
// set `on` before each call. A switch is read when the work it changes begins (a run, a node, an evaluation, a generator).
#ifndef T5D_REUSE_HPP
#define T5D_REUSE_HPP

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace t5d::reuse {

struct Switches {
  // Inside one node (group "node").
  bool list = false;     // the search's own move list handed to its generator
  bool floor = false;    // a quiescence generator leaves out options that can't be in a capture turn
  bool notest = false;   // a play is not tested for pseudo-legality a second time
  bool orders4 = false;  // a point's creation orders 4, 4, 8 and 16 at a time before the usual 32, and failed placements kept over a pause
  bool lent = false;     // the store's tables lent from the generator's per-thread pool
  // From one evaluation to the next (group "facts").
  bool royal = false;    // royal captures listed a source board at a time (carries nothing)
  bool own = false;      // what a head does on its own board kept with the board's cached record
  bool lines = false;    // what leaves a head kept with what stood at the places it was read from
  bool ask = false;      // the fact list built only when it is asked for (own and lines save nothing without it: the list
                         // needs every walk)
  bool masks = false;    // a quiescence node reads captures and defended squares as bitboards, not from the list of facts
  bool evals = false;    // what a search reads of an evaluation kept by position in the evaluator, and not made again (only with ask)
  bool reread = false;   // a timing arm: under lines everything is read again each time, so that only the bookkeeping is left
  // From one generator to the next: a short budget after two empty stops of a side.
  bool barren = false;
  bool steps = false;    // ... after one already, and shorter with each: a quarter, an eighth, a sixteenth, a thirty-second
  // From one sibling to the next (group "replies").
  bool mainrep = false;    // refuting replies tried first at main nodes
  bool checkrep = false;   // ... and at quiescence nodes in check, repaired where they no longer fit
  // From one generator to the next: failures kept as lines on the boards.
  bool carry = false;    // every failure
  bool carry1 = false;   // only failures that restrict at most one board
  // The generator's turns of one score in an order fixed by the position and the scores alone, whatever failures it knows.
  // carry and its arms bring it with them; by itself it is for measuring what the order costs.
  bool ties = false;
  // In one generator, nothing carried: a box's bound lowered by what its unmatched jumps must cost.
  bool pairs = false;
  // Trial arms of the two, for measuring alone: at most two or three boards; nothing used, only found.
  bool carry2 = false;
  bool carry3 = false;
  bool carry0 = false;

  bool carries() const { return carry || carry1 || carry2 || carry3 || carry0; }
  bool fixed_order() const { return ties || carries(); }

  friend bool operator==(const Switches&, const Switches&) = default;
};

/// "base" or "" for none; otherwise names joined by '+': a field's name, a group's name (node, facts, replies), or "all"
/// (everything but carry1, ties, pairs, the trial arms and reread). A name that starts with '-' switches its field or group
/// off again: "all+-carry".
inline Switches parse(std::string_view text) {
  Switches s;
  while (!text.empty()) {
    const std::size_t end = text.find('+');
    std::string_view name = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    bool v = true;
    if (!name.empty() && name.front() == '-') {
      v = false;
      name.remove_prefix(1);
    }
    const bool all = name == "all";
    bool known = all || name.empty() || name == "base";
    const auto set = [&](std::string_view field, std::string_view group, bool& f) {
      if (name == field || (!group.empty() && name == group) || all) {
        f = v;
        known = true;
      }
    };
    set("list", "node", s.list);
    set("floor", "node", s.floor);
    set("notest", "node", s.notest);
    set("orders4", "node", s.orders4);
    set("lent", "node", s.lent);
    set("royal", "facts", s.royal);
    set("own", "facts", s.own);
    set("lines", "facts", s.lines);
    set("ask", "facts", s.ask);
    set("masks", "facts", s.masks);
    set("evals", "facts", s.evals);
    set("barren", "", s.barren);
    set("steps", "", s.steps);
    set("mainrep", "replies", s.mainrep);
    set("checkrep", "replies", s.checkrep);
    set("carry", "", s.carry);
    for (const auto& [field, f] : {std::pair<std::string_view, bool*>{"carry1", &s.carry1}, {"ties", &s.ties}, {"pairs", &s.pairs}, {"carry2", &s.carry2}, {"carry3", &s.carry3}, {"carry0", &s.carry0}}) {
      if (name != field) continue;
      *f = v;
      known = true;
    }
    if (name == "reread") {
      s.reread = v;
      known = true;
    }
    if (!known) throw std::invalid_argument("reuse: no switch called '" + std::string(name) + "'");
  }
  return s;
}

/// Set from REUSE in the environment at the start (unset: every switch off, the base).
inline Switches on = parse([] {
  const char* e = std::getenv("REUSE");
  return std::string_view(e != nullptr ? e : "");
}());

}  // namespace t5d::reuse

#endif

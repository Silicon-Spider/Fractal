# Follow-ups from G1c, 31 December 2026

Two things the owner asked on 31 December 2026 to have written down and come back to. They are notes: nothing here is decided, built or scheduled, and `docs/SPEC.md` and `docs/DECISIONS.md` are unchanged.

## 1. Fix the missed mates in one

The owner's words: "Make a note to fix the mate in ones - make a note to maybe try strategies like Kairos' mate in 1 search."

**Where it stands.** NM16 asks that every mate in one in the start games is found at depth one. The default search finds 462 of 475 and misses 13. It misses 10 with every pruning device off (`G1c-mates.md`; `docs/MEASUREMENTS.md`, entry 28).

**The cause is order, not depth.** The root's generator reaches its node budget before it yields a mating turn. Nine of the first ten misses are a single quiet move that travels, and the root's order puts those behind every turn with a capture. A budget thirty times larger still misses four or five and leaves one or two searches unfinished after two hours, so a larger budget alone does not fix it.

**What to try: a separate scan for a mate in one at the root.** It looks for checking turns before the generator's order matters.

- **What Kairos does,** from the prose of our own reading passes and not from its code: it scans the root for a mate in one and plays it at once (`time-management-2026-12-15.md`). It also searches checks given by timeline-creating moves right after the remembered turns, at the root and at ply 1, and probes them for a mate in one at plies 1 and 2 (`ideas-2026-12-01.md`). Its figures for the pieces are +10.5 ± 9.4, +9.2 ± 6.5 and +9.1 ± 8.2 Elo. The same one ply deeper lost each time.
- **A form for Fractal,** to be designed from the rulebook and this note:
  1. List the mover's single moves that would give check, the travelling ones included.
  2. Try each as a turn: alone, then completed by the generator with that move held.
  3. Replay the turn whole and pass the submission test.
  4. Ask the detector whether the other side has any legal turn. It is mate only if the detector proves there is none.
- **Why it could work:** the enumeration that uses no scores reaches eight of the ten witnesses within 3,500 turns, where the root searched 8,592 to 18,970 without meeting one.
- **Rules it has to keep:** no per-move exact legality in the search, a turn is legal only when replayed whole, and a stopped detector proves nothing.
- **It is arm NX22's idea at the root alone.** §6.4 leaves "checks first" out of v1, so it needs a written proposal before it goes in by default (`G1c-mates.md`, ruling 7, alternative (b)). It can be built behind a switch that is off.
- **Test it on** the 13 misses first, then all 475 with `fractal-searchcheck --mates`, then the cost at positions with no mate, which is nearly all of them.

**The rule about other engines applies.** Kairos is read for ideas only. Whoever builds this works from this note and the rulebook, with Kairos's source closed.

## 2. Come back to the evaluation's share of search time

The owner's words: "For the Eval taking most of the time make a note as well. Isn't it standard for most of an engines time to be spent on eval? Stockfish for instance has that but still make a note to double back on that later."

**Where it stands.** On the MacBook Air the evaluation takes about 64% of search time at depth 1 and 70% at depth 2. NN12 allows at most 50% (`docs/MEASUREMENTS.md`, entry 27). These are readings and not the verdict, which is the desktop's.

**A large share is normal for an engine with an NNUE.** Such engines commonly spend about half their time or more in the network and its updates. That is general knowledge and not a citation: a search on 31 December found no published profile of Stockfish's split. The nearest published fact is that Stockfish's search speed roughly halved when it took its first NNUE, and it still gained strength. So 64% is no fault by itself, and NN12's 50% is this project's own budget.

**What matters more is what one evaluation costs,** since that sets how many nodes a second the search gets.

- **The search does not make an evaluation slower. It evaluates wider positions.** Entry 27's figures come to 149 to 157 µs an evaluation inside a search at depth 1 and 100 to 109 at depth 2, against entry 18's 11 to 32 µs alone, but on different machines and positions. On 31 December the owner asked for both on one machine. A scratch program recorded every position that 59 depth-1 searches evaluated (at most 1,500 nodes each), then timed the evaluator alone over the same positions in the same order, on a quiet cloud machine (`docs/MEASUREMENTS.md`, entry 31).

  | Positions | Evaluations | Timelines, mean | µs an evaluation |
  | --- | ---: | ---: | ---: |
  | The games' turn starts under 50 boards, as entry 18 | 19,927 | 1.41 | 38 |
  | Positions evaluated in searches from such roots, inside the search | 23,682 | 3.32 | 88 |
  | The same positions, alone | 23,682 | 3.32 | 85 |

- **So the cost follows the number of timelines.** Inside a search it is about 24 µs at one timeline, 49 at two and 144 at five to eight. At turn starts of the same width it is about the same at one and two timelines, and 17% to 26% more from three to eight. 96% of the board records a search asks for are already cached, but the relation facts are read again for every timeline at every evaluation. That reading and the rows it feeds are 88% of the time.
- **The attack channel is about 84% of an evaluation** (`G1b-cost.md`), and most of that is asking the move generator for every relation again at each node.

**What to look at, in order:**

1. The relation scan done incrementally: read again only what a turn changed. By the figures above it is the largest part of the cost and most of it is repeated.
2. The desktop's figures for the same comparison.
3. The three ways `G1b-cost.md` lists: a scan inside the rules engine, attacks alone (arm NX4), and leaving out defences onto history boards.
4. Whether NN12 should be a bound on the share at all, or on microseconds an evaluation or nodes a second. A share can be met by making the rest of the search slower. NN12 is a committed decision, so changing it needs a written proposal and the owner's ruling.

**When:** after the desktop's NN12 measurement, and before Phase 2 sets its node budgets, because the cost of an evaluation can come to decide how much self-play the desktop can produce. **It does not decide it today.** At about 300 nodes a turn and today's generator budgets the turn search takes nearly all of self-play's time, and the evaluation about 1% of the 1,000 games' seconds, by a profile of the slice scaled up from another machine (`docs/MEASUREMENTS.md`, entry 33). So the turn search's speed and the q-node budget come first for self-play, and the share is measured again at Phase 2's node budgets.

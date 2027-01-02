# Part E: what each builder and attacker reported

## alloc

The prototype is now one file of our own, src/small_blocks.cpp with include/fractal/small_blocks.hpp. CMake links it into four programs (fractal, fractal-sets, fractal-selfplay, fractal-match) and into no library. On games not used while writing it, it takes 5 to 11% off the search time against the start tree. Its sum was lower than the prototype's in all four samples of that batch. Every search was identical in turn, value, bound and all counts, under R and under base.

How it works: each thread keeps its own free lists and holds at most two batches per size. Full batches go to a shared stock, so blocks that one thread takes and another frees come round again. A thread's lists go to that stock when it ends. Forms of new with an alignment stay with the system. Past a settable bound, or when the system gives no more, small requests fall back to malloc. After that the new-handler is called, and then bad_alloc is thrown.

Memory: the engine's peak working set is the same within 1 MiB, with about 14 to 17 MiB more committed. The worst case was four self-play games in one process: working set 98.6 against 70.3 MiB, committed 109.2 against 68.3 MiB. Slabs are never given back to the system.

The remaining callers are not worth chasing. Time outside the program fell from 10-12% to about 2%, new and delete cost about 1.5% more, and the largest single caller is 0.7%. Three cheap variants showed no gain and were dropped.

Not done: the POSIX branch ran only against a stand-in for mmap and mprotect on Windows, because this machine has no POSIX compiler. The full fractal-tests suite and the gate were not run.

**The attack:** The central claim holds: I found no search, self-play record or engine output line that the allocator changes. The speed gain also holds on fresh games. The memory claim does not: with 84 block sizes a self-play process keeps growing. I made that smaller but did not remove it.

My clone is SCRATCH/reuse2/s-alloc-break, two commits on top of c3ee53a. Commit 261f195 has the sizes, tests, header text and inventory. Commit 403ab31 is the CI step alone, so it can be dropped on its own.

**Equality**
- I compared every count over about 660 searches of c3ee53a and about 810 of the mended version, under R and base, at 300 and 3,000 nodes. Many came from self-play games that reach 200 to 399 boards. None differed.
- Two more builds ran beside each of them. One was the checked build. The other was a wild allocator of mine that hands blocks out in random order, full of random bytes. They searched the same too, so the search reads no uninitialised memory and does not depend on addresses on these samples.
- 200 self-play games (100 to 299) gave the same records from the start tree, from c3ee53a and from the mended version, apart from times.
- The engine program on one thread printed the same lines apart from time and nps, at 18 positions.

**Attacks**
- My own stress program had up to 16 threads that start and end, frees across threads, destructors that run after the hand-over, and the bound switched on and off. It ran on the plain and the checked build, on c3ee53a and on the mended version. No block was broken.
- Ending the program while other threads allocate never hung: 25 runs on c3ee53a and 15 on the mended version.
- In a process short of memory it mostly behaved like the system's allocator. Runs of both kinds sometimes died there. I take that to be thread stacks that could not grow, but did not prove it.

**Mends**
- There are now 44 block sizes in place of 84 (one constant, the class formula and the header text). Speed is the same within the noise.
- Five tests are new. The older tests use other block sizes, because they need one size each to themselves.
- CI now runs the two test programs on Linux and Windows.

**Checks on the mended tree**
- Both block test programs pass 16 of 16, with the inventory recorded again by its own command.
- check_docs reports 0 problems, and copy_check has nothing in these files.
- check_provenance reports 106 failing, the same number the author gave. The ones I saw are oracles/ files missing from this private tree and four engine headers from earlier merges.

**Kept:**
- The programs' own global operator new and delete: small blocks (up to 32 KiB) from per-thread lists, with a bound on what a thread keeps, a shared stock, a hand-over when a thread ends, and a fallback to malloc. CMake option FRACTAL_SMALL_BLOCKS (default ON) and function fractal_small_blocks(targets). (include/fractal/small_blocks.hpp, src/small_blocks.cpp, CMakeLists.txt). Why nothing changes: It changes only where a block comes from. No library or search source was touched. Searches stopped by nodes were identical in every count in all batches. A search stopped by the clock gets further in the same time, as with any speed-up.
- Two test programs from one source: fractal-blocktests and fractal-blocktests-checked. The checked one catches a block freed twice, a wrong pointer, a wrong size and a write after the free. They have an inventory of their own and are not built under sanitisers. (tests/blocks/test_small_blocks.cpp, tools/inventory/fractal-blocktests.tsv, CMakeLists.txt). Why nothing changes: Tests only; no engine program links them.

**Tried and dropped:**
- Prefetching the next free block when one is taken: 1.012, 1.041, 1.004, 1.039 on the four samples against the same build without it. No gain, slower under 50 boards.
- Bypassing the rules engine's own pool (engine/src/pool.cpp) so that its blocks come straight from the new lists: 1.004, 1.005, 1.011, 1.030. No gain.
- Dropping the generator's clock reads per step (note_work in hypercuboid.cpp), which only feed the PROTO_LOG print: 0.7% of the self-play profile in note_work, but timed at 1.007, 0.992, 1.012, 0.992. Within the noise.
- Avoiding the remaining callers with reserve or reuse: not built. By profile the largest are BoardBuilder::publish at 0.6 to 0.7% and Multiverse::append_board at 0.2%; the rest are at or below 0.3% each.

**Other ideas:**
- Smaller slabs (128 KiB), or committing a slab piece by piece, should cut the 14 to 20 MiB of extra committed memory. Not tried.
- Giving wholly free slabs back to the system or to another size would lower the peak when one process plays many games. In the self-play run one size (1,280 bytes) held 25 MiB that was free by the end. Not tried.
- threads_node_cap needs a look by its owner. It fails when no helper thread gets a node in before the 300-node cap in 20 tries; my guess is that the search has become too fast for it.
- The profile-guided build was not timed with this version; the earlier figure with the prototype was 0.80 to 0.86.


## build

(1) THE LINK-TIME FAULT IS THE COMPILER'S, NOT OURS. g++ 16.2 (MSYS2) keeps thread_local variables in the program's .tls section and gives each thread a copy. When a loop's counter reaches an array inside a thread_local that belongs to another unit, g++ takes the address of the program's own copy (through .refptr.NAME) and not the thread's (through %gs:88).

A program of two small files shows it at -O1, -O2 and -O3 with no link-time optimisation at all: it prints 0 where 15 is right. It is in tools/tests/test_check_tls.py. Others have reported the same fault: MSYS2, MINGW-packages, issue 34789. By a summary of that page it is confirmed there and filed upstream as GCC PR 129810; I did not open the GCC entry.

How it reached us: `static thread_local relscan::Scan scan` in evaluate_under is passed to KeptLines::read. Link-time optimisation puts the two in different units and carries the address across. The scan then notes how far it looked (reads_.walk) in the wrong copy, so every kept part is stored with walk 0 0 0. A part with no places to compare always seems to hold still, so stale parts are used again.

This differs from the description I was given. In my runs the first checked evaluation was right, add() added the right sums, and the second evaluation was wrong in heads 1 and 6. The fault shows on all three kernel paths, scalar included.

Our code is legal C++: I found no undefined behaviour and no broken one-definition rule on this path. No thread_local in the tree is declared in a header, so an ordinary build cannot meet the fault; link-time optimisation can. The shipped commit baa805f is clean: I built it at -O2 (all its default programs), and its main programs at -O3 and with -flto, and the new checker found nothing in any.

The narrowest safe form: take the variable's address through an empty asm statement (this_threads() in src/evaluator.cpp), at that one place. With it the link-time build passes the evaluation check on games 233, 13 and 513. tools/check_tls.py looks for the fault in any finished Windows program.

(2) PROFILE-GUIDED BUILD: tools/pgo.sh, with the CMake options FRACTAL_PGO and FRACTAL_O3, all off by default. It takes 0.89 to 0.92 of the plain build's cycles at -O2, and 0.87 to 0.91 at -O3. -O3 alone, with no training, takes 0.91 to 0.97. No search differed in any count, under base or R.

Link-time optimisation itself gains nothing: 1.01 to 1.04 alone, and 1.00 on top of the profile.

**The attack:** I could not make any search change, and the speed claim holds. The faults I found are in the checks around the change, not in the engine. I mended them in tools/pgo.sh, tools/check_tls.py and its test; no engine source changed in my commit.

EQUALITY. I built the profile-guided -O3 program myself with their script. It played the same 32 training games as theirs.
- fractal-sets, start build against mine, every column but the cycles: about 1,680 rows at 300 nodes and 700 at 3,000, half under base and half under R. None differed. The rows reach 398 boards, and about 280 are at 200 boards or more. All the wide rows come from self-play, because the human files have no position that wide.
- On the avx2 and scalar paths, 276 rows a path: none differed.
- 72 fresh self-play games with two test nets (R and base, one batch at 3,000 nodes, up to 514 boards), plain against profile-guided: no line differed.
- Evaluations against a fresh evaluator: search (wide games too), walk, invent (20,000 made-up multiverses) and royal all pass on the profile-guided build.
- A build that traps on undefined behaviour and fills unset variables with a pattern searched 1,600 rows with no trap and no difference. So I found nothing on the single-threaded path for -O3 or the profile to exploit.
- No wide vector is kept on the stack with an aligned access, which is a known g++ fault on Windows.

THE THREAD_LOCAL FAULT is real, and the mend works. A link-time build without the asm statement fails factscheck's invent after 27 evaluations and its search at game 195. With the statement, search, walk and invent pass, and 306 wide rows agree with the start build.

THE MAIN WEAKNESS. "No search differed in any count" hardly tests this kind of fault. Every search comparison uses the starting net, whose relation weights are all 0. The known faulty link-time fractal-sets differs from the start build in only 1 of 616 searches. With the scan's record lost on purpose, 1 of pgo.sh's 32 games changed; with a test net, 7 of 8 did. pgo.sh now plays a few games with a test net as well, outside the counts.

FAULTS PUT IN ON PURPOSE.
- Four in the thread_local mend and its checker. Their tests noticed 1, mine notice all 4.
- Two in the build script: counts deleted after training, and a final build with the scan's record lost. The old script passed the first, and its games missed the second (0 of 5 changed). The mended script stops at both.

SUITES on the profile-guided build.
- fractal-tests: 517 of 536 pass. Of the 19 failures, 18 are on the builder's list.
- The other is threads_node_cap, which needs a helper thread to start in time. In one busy spell it failed 11 of 30 on the plain build and 4 of 30 on the profile-guided one. Later it failed 0 of 67 on each of the unchanged, plain and profile-guided builds.
- t5d-tests: 364 of 369, as they said. check_docs: 0 problems. check_provenance: 106 failing, the same as before.
- copy_check: 8 matches, all in tools/bench and tools/reuse files that this change does not touch. Someone needs to settle those before a merge.

One correction: two trainings do not give exactly the same counts, and the programs differ in about 7,000 bytes. I corrected the comment in pgo.sh.

**Kept:**
- The address of the evaluator's thread_local Scan is hidden from the compiler (this_threads), so that a link-time build writes to the thread's own copy. Also a checker for finished Windows programs, and its test. (src/evaluator.cpp, tools/check_tls.py, tools/tests/test_check_tls.py (commit acdfc83)). Why nothing changes: It is the same object at the same address; only the compiler's knowledge of the address is taken away. Plain builds were right before and search the same now. It is a safety change, not a gain: the plain build against the mean of the two runs of the start build is 1.001 [0.990, 1.015] on games and 1.010 [1.004, 1.016] on human positions, where the start build against itself gives 1.002 and 1.019.
- A profile-guided build as a script (counting build, training, build with the counts, every training game compared, thread_local check), and -O3 as an option. Nothing changes unless they are asked for. (CMakeLists.txt (FRACTAL_PGO, FRACTAL_O3), tools/pgo.sh (commit 23a97b9)). Why nothing changes: No source line changes; only code layout, inlining and loop shapes do. The evaluation is integer arithmetic and the search is limited by nodes. Checked: all 32 training games give the same line in the plain, counting and final builds, and no timed search differed in any count.

**Tried and dropped:**
- Link-time optimisation, with the fault mended: 1.035 [1.006, 1.061] on self-play, 1.008 [0.998, 1.019] on human positions, 1.03 to 1.08 under base. Slower or nothing.
- Link-time optimisation on top of the profile: 0.999 and 0.997 of the profile alone. Nothing.
- Other ways round the compiler fault, tried on the small programs only: -mcmodel=small and -fno-ivopts both give the right answer, but act on the whole program. -fno-tree-ter, which the public report names, does not help here.
- Training on self-play alone against positions from human games alone (16 games each): human training is 0.981 [0.972, 0.990] of self-play training on human positions and 1.002 on self-play. So the sample matters by about 2% at most; the script trains on both.
- Training under the wrong switches (base) and timing under R: 1.006 on self-play and 1.004 on human positions against the right training, but 0.930 against 0.890 on human positions of 50 to 99 boards. Small, yet a reason to train with the switches that will be used.

**Other ideas:**
- -O3 alone is a gain of 3 to 9% for one flag, with no training and no stale-profile risk. Moving the project's release build from -O2 to -O3 is a decision for the owner: CMakeLists.txt keeps -O2 because the copied engine was built and measured so.
- Run tools/check_tls.py on Windows builds as a standing check, and drop this_threads() once the compiler is fixed. The checker's test compares it with what the small program prints, so it goes on holding under a mended compiler.
- The profile with the small-block allocator was 0.80 to 0.86 in the earlier round. I did not repeat it with -O3.
- threads_node_clock should be looked at by whoever owns the merged tree: it fails about half the time there.


## judge

One change in judging turns is worth keeping: the royal-capture scan (royals_safe, in_check) now looks at other boards only for pieces that stand where some royal could be captured from. It takes about 2 to 4.5% off a 300-node search, and every search counter stayed identical in all comparisons.

Size of the gain. Two sources agree on that range. In the sampling profiles the set scan's share fell from 4.4% (human, under 50 boards), 6.9% (human, 50 to 99) and 5.5% (self-play) to 2.1% (human, under 100 boards together; no self-play profile was finished after the change). In the timings, self-play and human 50 to 99 came out at 0.95 to 0.97 every time. Human games under 50 boards are less certain: three batches gave 0.953, 0.951 (in that batch the old build against itself was 0.967) and 0.992. I would count on about 2.5% there. The machine was busy with about ten other processes, and the same build against itself moved by up to 3 to 5%, more than the printed intervals suggest.

The rest of the area is flat at this resolution. 97% of the finished creation orders tested in human games (81 to 97% in the self-play games counted) are safe, and nearly every one is handed to the search, so the states have to be built. Seven other ideas were built and timed (or, in one case, only bundled). None was distinguishable from noise, including a table that serves 60 to 97% of plays from earlier ones. What is left is spread thin: about 3.6% in apply, 2.6% in record and 2.0% in royals_safe on human games.

**The attack:** I found no input on which the change gives another answer. The engine code is the builder's, unchanged; my one commit only adds two tests, because their tests missed two of the ten faults I put in.

Reading: every board a piece can reach in another place has the attacker to move, so the kept squares cover every royal that can be captured there. Each of the six masks contains every square its walk can use. The squares are carried by copy, move, assignment and clearing, and recounted when a head is replaced. There is no shared state, no growing memory and no dangling reference.

Equality, with the turn and the whole line compared as well as the counts: no difference in 885 searches of 300 nodes (647 under R, 238 under base) and 201 of 3,000 nodes (154 under R, 47 under base). The recorded human games stop at 176 boards, so the wide positions are self-play games of up to 399 boards.

Checking build: a copy that asks the copied line scan, and counts the squares afresh, at every scan inside real searches. About 1.56 million yes/no scans, 55,000 capture lists and 141,000 check tests agreed, 131,000 of the scans on 200 boards or more. It ran with undefined-behaviour traps and the tree's own reuse checks. One of its six runs hit my time limit with nothing wrong up to there.

Attack program: about 1.5 million random multiverses (1x1 to 8x8 boards, up to about 260 timelines, rule options switched, random edits) gave no difference.

Suites: t5d-tests 364 passed and 5 failed: 2 are in the base list and 3 need a program the base run skips. fractal-tests, in the groups the builder left out plus pool and legality: 285 passed, 4 failed, all four in the base list. fractal-legality --verify: 23,308 positions, 446,424 scans, 0 differences, output identical to the old tree's.

Speed: the gain is real and about the size claimed, 1 to 6% by sample, mostly 3 to 4%. The scan alone takes 0.33 to 0.71 of its old time. The machine was fully loaded throughout.

**Kept:**
- Multiverse keeps, for each colour to move, the set of squares on which some board with that colour to move holds a royal of the other colour (royal_squares). It is updated as boards are added and recounted when a head is replaced. Once per scan, the set scan turns it into six masks: the royals' own squares, their files and ranks, their diagonals, king steps, brawn captures, and knight steps. Each opponent board's pieces are cut down by these masks before any line to another board is walked. Most boards then need no look at another board. in_check adds the royals on the boards it passes. (engine/include/t5d/multiverse.hpp, engine/src/multiverse.cpp, engine/src/check.cpp; new test file tests/test_royal_squares.cpp, added to CMakeLists.txt; PROVENANCE.md rows for the two multiverse files). Why nothing changes: A capture on another board needs a royal on a square the attacker reaches by that piece's step within the board, and every such square is in the kept set. So the masks remove only pieces that cannot capture on another board. The walk itself, the blocking rules and the captures within a board are untouched. The copied line scan stays as the reference, and the new tests hold the two equal.

**Tried and dropped:**
- Counting heads by column from the present on, so that the present moves on without rescanning every timeline (rescan is 2.0% of self-play, little in human games): 1.010 / 1.015 / 1.026 (self-play / human under 50 / 50 to 99) against noise of 1.004 / 0.984 / 1.038. No gain.
- A table of 512 timelines that earlier plays made, shared by all generators of a search. By a count of source boards, 60 to 97% of plays had been made before, most within the last 64. Same search, 0.988 / 1.010 / 0.996 against noise of 0.997 / 1.008 / 0.987. No gain; my guess is that reaching the kept objects costs what building new ones does. The patch is kept in s-judge/build/played.diff and played.hpp.txt.
- Three small things together: the last creation played on the state itself instead of a copy; the second pseudo-legality test also skipped where rules differ only in promotions or family; a faster rescan. 1.021 / 1.010 / 1.000 with 12 repeats against noise of 1.020 / 1.008 / 1.016. No gain.
- The first 32 successor keys in a plain row instead of a hash table: 1.010 / 1.015 / 1.054 against noise of 1.004 / 1.021 / 0.996. No gain.
- The three small things and the row of keys together: 0.992 / 1.024 / 0.947 against noise of 1.016 / 1.009 / 0.985. The samples disagree, so it was not kept.
- Board history in chunks of 8 or 4 instead of 16, so that fewer references are copied per play (timed on top of the row of keys): 1.026 / 1.033 / 1.007 and 1.019 / 1.013 / 1.020. No gain.
- Per option of a node, remembering whether its new board attacks a standing royal: not built. Once the masks are in, the whole scan is about 2% of a human-game search.

**Other ideas:**
- Reading the captures of failed points (capture_region and the capture list) still takes about 0.9% in human games although only about 3% of points fail. Reading the line straight from the set scan's hit instead of walking every direction of the piece again could save perhaps half a percent. Not tried.
- Timelines and boards are counted with locked instructions. Counts without locks would be cheaper but are unsafe while boards may be shared between threads, so I did not try it.
- A better timing method would help more than another small change: on the shared machine the same build against itself moves by 1 to 5%, so changes of 1% cannot be told apart. With human samples each build is one long process, so its place in the round matters. Repeats in a multiple of the number of builds, or two copies of both builds pooled, reduce that.


## eval

The same searches now take about 0.90 to 0.94 of the time under R. On the sample I did not tune on: self-play 0.900 (median search 0.880), human under 50 boards 0.928, human 50 to 99 boards 0.919, human 100 to 199 boards 0.914. No search differed in any count, under base or R.

About half to two thirds of the gain is the first change, which removes scalar loops in the evaluation's last phase. The release build is -O2, so the compiler had not vectorised them. The other three are small: each saves 2 to 5% of an evaluation, or about 1% of a search.

On the evaluator alone, replaying the positions that searches evaluate, the first change takes 0.81 to 0.90 of the time. By multiplying the single steps, all four together should take about 0.75; I did not time that total directly.

The largest idea, a memo for positions already evaluated, was a loss and is not in the commit. 10 to 13% of evaluations do repeat within a run.

The other agents kept the machine at or near 100% load. I trust the whole-search totals, which two samples and two kinds of build confirm, more than the single small steps.

**The attack:** I found one real fault, and mended it. Apart from that, every search came out the same and the gain is real.

**The fault.** The new table of placements was filled when the evaluator was made and again inside clear(). The header allows a net to be edited after either, as long as the evaluator holds no records. An evaluator used that way read the old net's placements and evaluated wrongly, with the switches off too. The old tree gets this right. I found no engine code that edits a net this way, so no search was wrong. The table is now made by the first evaluation, and by the first after a clear().

**Equality.** I compared every column but the cycles, plus a hash of the turn, the line and all search counters, which their tool does not print.
- R: 2,293 searches, 160 of them at 3,000 nodes, none different.
- Base: 643 searches, 58 of them at 3,000 nodes, none different.
- FRACTAL_SIMD=scalar and avx2 under R: 154 searches each, none different.
- Width: up to 399 boards, all from self-play. The recorded human games I sampled had no position of 200 boards or more.

**Attacks.** My program fractal-evalbreak (tools/reuse/eval_break.cpp) has three modes:
- `edit`: the net edited while an evaluator stands. This found the fault.
- `caps`: a net whose every pooled component is 127, with board counts just under and over the 64-board limit. 3,888 evaluations equal.
- `pool`: a few boards placed again and again, so the kept-lines table holds many versions of a part. 160,000 positions equal.

Their own checkers also passed on seeds and games they had not used. A build that traps undefined behaviour and out-of-range container access ran clean on my program, evalparts and facts_hunt.

**Reading.** I found no stale part, lifetime fault or threading fault. The kept-lines table takes about twice the memory per evaluator (roughly 1.3 MB by my arithmetic, not measured), and it stays bounded by the widest position.

**Faults put in on purpose.** Their tests noticed all six: the cap looked for too late, a part overwritten in a full set, parts believed after a drop, a timeline's first board skipped, past boards of inactive timelines counted, and Black's view given White's zone. Only evalparts noticed the overwritten part, so it must be run alongside facts_test.sh.

**Time.** On two fresh samples the mended build took 0.87 to 0.88 of the old time in self-play and 0.91 to 0.95 in human games. Self-play is slightly better than they claimed. The mend costs nothing I can measure: the gaps between their build and mine go both ways.

**Other tests.** In 273 test runs over the evaluator and its neighbours, the only failures were six tests that fail in the base list too. The provenance failures are the old tree's own, and no copy match lies in a changed file.

**Kept:**
- Last phase of an evaluation (c79d877). A head's 16 placement components come from a table of the 432 possible placements, made with the evaluator and again by clear(). A head's role and both views' placements come from one reading of the state (head_place). Past boards are summed in 16 bits. The caps are only looked for where more than 64 boards share a role, or there are more than 64 past boards. (src/evaluator.cpp, src/features.cpp, include/fractal/evaluator.hpp, include/fractal/features.hpp). Why nothing changes: The table holds what the old formula gives for each placement, and the formula still runs when clips are counted. 64 boards of at most 127 sum to at most 8,128, under the cap of 8,191, so no skipped cap could have acted. Above 64 past boards the old 32-bit path runs.
- Kept lines (81a472d). The table has 256 sets of eight parts instead of 256 sets of four. The same pieces' walks may be there in several versions, each with what it read; before, a new version overwrote the old one. Tags and use marks lie together, so a set is asked in one or two cache lines. 25 to 43% fewer parts are scanned again. (src/keptlines.hpp). Why nothing changes: The test for using a part again is the old one: same pieces by number, same place and side, and every place it read holds the same board number now. The tag only rules parts out. More versions mean more chances to pass that test, not a weaker test.
- Relation scan (c93dfc3). Facts are turned into net rows through a compact map (576 entries of 128 bytes, 74 KB) instead of two lookups in a 442 KB table. (src/relscan.hpp). Why nothing changes: When the compact map is made, all 110,592 rows are compared with fractal::live_row_map(), and it throws if one differs. The old map stays as the reference.
- Records phase (e14b684). A board's lineage parent is looked up only when the board has no entry in the cache. A timeline's activity is asked once instead of once for each of four past boards. The boards about to be read, and the first two entries of their cache sets, are fetched ahead. (src/evaluator.cpp, src/features.cpp, include/fractal/evaluator.hpp, include/fractal/features.hpp). Why nothing changes: The parent was never used on a hit. The past role is the same function of the distance from the head, for the boards an active timeline holds. Prefetching changes no value.
- Checker fractal-evalparts (cd92ff0): holds each new routine equal to the one it took over from. No arguments, about 7 seconds. (tools/reuse/eval_parts.cpp, CMakeLists.txt). Why nothing changes: A test only; no engine code.

**Tried and dropped:**
- A memo of positions already scored in the run (found by Zobrist key, confirmed by comparing the whole state, states held). 10 to 13% of evaluations repeat within a run, yet searches took 1.01 to 1.03 of the time with 256 entries, 1.04 to 1.10 with 1,024 and 1.04 to 1.09 with 4,096 (noise about 1%). Trusting the key alone and holding nothing was no better: 1.04 to 1.08. A control build with the memo never used was itself 1.02 to 1.06, so part of this is code layout, but no gain showed in any arm. Patch of the key-only arm: s-eval/build/memo_keyonly.patch.
- Kept lines with 512 or 1,024 sets: only 1 to 3% fewer scans than 256 sets, and no faster; 128 sets are nearly as good (0.96 to 0.99 of an evaluation).
- Kept lines from two or three timelines on instead of four: 0.985 to 1.01 and 0.92 to 1.01 of an evaluation, with noise of 0.95 to 1.02; nothing for small positions, which it was meant for.
- Not copying a parent record's on-board part, which is dropped right after: 0.99 to 1.00 of an evaluation, nothing.
- Cache entries and their records aligned to 64 bytes: 0.97 to 1.07 of an evaluation, nothing.

**Other ideas:**
- Not tried: keep a timeline's share of the records phase (its past boards' sums and its head's record) while the timeline is the same object as at the last evaluation. That holds for 70 to 78% of timelines in wide self-play positions but only 15% in small human ones. My estimate is 1 to 2% of a search in wide positions and under 1% elsewhere. It would have to refresh the cache's use marks now and then, or parents are evicted and their children built from scratch.
- Not tried: the relation scan is still the largest part of an evaluation, roughly 40% by a profile taken before the row map, in human positions under 50 boards. Scan::at() goes through the multiverse, the timeline and its blocks at each step; a flat list of each timeline's boards made once per evaluation would shorten that.
- Measurement: two builds of nearly the same source differed by 2 to 5% through code layout alone, which the start+ column cannot show. For changes under 5%, build both sides with -falign-functions=64 -falign-loops=32 -falign-jumps=32 as well.
- With positions repeating at 10 to 13% of evaluations, the whole quiescence node probably repeats too. Reusing more than the evaluation there would change the search's counts, so it was only noted.


## setup

I kept two changes. Together, under R, a 300-node search takes 0.94 to 0.98 of its time on human positions under 100 boards, 0.96 on self-play, and 0.92 on Reversed Royalty games. No search differed under R or under base.

1. Listing a position's moves is about three times faster. The boards around the source board are looked up once, and directions that lead nowhere are removed for all pieces together. This is nearly all of the gain. Listing fell from 6 to 9% of a search to 1 to 3% in a later profile of other games.
2. Reversed Royalty games now use the switches `list` and `notest`. They were shut out only because the rule family, which is just a label in the ruleset id, made the rules compare unequal to the defaults.

Nothing else I tried in building the generator or scoring its options was measurable on whole searches. Three such changes saved about 2 to 9% of the constructor in a micro-benchmark, which I estimate at 0.3% of a search, so I dropped them. What is left there (about 11% of a search for building, 4% for dropping the generator) is spread over many small items.

The existing switch `lent`, off in R, now measures about 2% faster with the same searches, because the rest has become cheaper. I left it off: that is a settings decision, and it has a memory cost.

The machine was fully loaded by other sessions, so differences under about 2% are not resolved.

**The attack:** I could not make any search or move list differ. The speed gain is real. My mend adds tests and provenance rows only.

**Reading the change**
- I found no stale cache, lifetime fault, shared state or growing memory. The new lister is about 6 KB on the stack, and everything it remembers is reset for each board.
- Opening the switches `list` and `notest` to any rule family and promotion set is sound. Neither changes where a listed move may still be played.

**Move lists**
- The quicker listing equals the copied one on about 704,000 states, with no difference.
- The states come from human games, self-play games of 200 to 534 boards (up to 173 timelines), and random play of every variant to 399 boards, with and without random rule options.
- They cover both colours, states inside a turn, boards with up to 466 moves, and about 1.4 million moves of eight or more turns.

**Whole searches**
- I compared the turn, the line, the result and every counter; the builder's tool compares neither the turn nor the line.
- There was no difference on any of these:
  - R, 300 nodes: 3,272 positions, 232 of them with 200 boards or more.
  - R, 3,000 nodes: 373 positions, 33 of them that wide.
  - Base: 1,588 positions at 300 nodes and 141 at 3,000, 159 of them that wide.
- The same comparison does report a deliberately faulty build.

**Checked build**
- It traps on undefined behaviour, fills locals with a pattern, and tests every handed-over list and untested play again.
- It ran clean on random play, a third of the human turn starts, 418 generators under random promotions (235 of them Reversed Royalty), and searches of three Reversed Royalty games and 86 human positions.

**Deliberate faults**
- I put in 13. The builder's tests caught 10.
- Two of the three misses were real gaps in the tests, now closed.
- The third, skipping the test when moves end at the shift, changed nothing in any generator, so it seems harmless.

**Suites the builder left out**
- `fractal-legality --verify` gave 0 differences on 23,308 positions.
- The relation, feature, kernel, evaluator, legality and notation cases fail only where the base list fails. Five of those six failures print the same lines as the starting tree; the sixth has the same failure count (1,468).

**Timing**
- A 300-node search under R takes 0.95 of its time on human positions under 100 boards, 0.97 on 100 to 199 boards, 0.91 to 0.95 on self-play, and 0.89 on Reversed Royalty.
- The builder's 0.93 for 100 to 199 boards looks too good: 45 searches with 8 repeats give 0.968, and a noisier batch of 34 searches showed nothing.

**Kept:**
- A board's moves are listed from its surroundings, read once (class BoardList), used by generate_moves, append_moves_of and append_board_moves. One bit set per piece holds the directions that lead to a board and stay on it; squares are read from bitboards; a slide's further boards are looked up once and shared. (engine/src/movegen.cpp, engine/include/t5d/movegen.hpp, tests/test_fast_listing.cpp, CMakeLists.txt). Why nothing changes: It gives the same moves in the same order. The copied functions stay as the reference (generate_moves_plainly), and rulesets that change sliders_cross_void, past_self_blocks or the plain_rules options still use them. Tests hold the two equal on 2,152 states of seeded games, under each of 17 rule options and 24 random sets of them, and on 19,500 scattered positions of every piece kind and board size. Two deliberate faults were both caught.
- The handed-over move list and the skipped pseudo-legality test now apply to the default rules with any rule family and any promotion pieces. The option floor is still read only under the exact default rules. (engine/src/hypercuboid.cpp). Why nothing changes: rules.hpp says no movement rule reads the family; it exists for the ruleset id. Promotion pieces change neither how the two listings agree nor the one question a play is still asked (J6). A test compares generators with and without `list+notest` on these rulesets: same turns, scores, results and node counts.

**Tried and dropped:**
- Keeping the scores the floor asks for, so start_best_first does not ask again, and testing for whole numbers without std::floor: about 1 to 3% of the constructor in the micro-benchmark, nothing visible on whole searches.
- Filling halves_, entry_, rewind_mask_ and branch_mask_ in one pass instead of three: 2 to 7% of the constructor in two micro-benchmark batches, nothing visible on whole searches.
- A leaner quiescence score (the board's designated move remembered): about 4 to 6% of a quiescence generator's constructor. My first version was wrong: the remembered board was stale after the scorer's constructor. Mended, then dropped with the others.
- Those three on top of the listing, whole searches: 0.948 against 0.938 for the listing alone on self-play, 0.933 against 0.930 and 0.936 against 0.950 on human positions. No gain beyond the noise.
- Not filling or raising heat_ outside the depth-first search: no change in the micro-benchmark.

**Other ideas:**
- Switch `lent` on. On a build with these changes and the dropped tries, R+lent over R was 0.978 on 143 self-play searches and 0.980 on 602 human ones (5 repeats, no interval taken; a control switch gave 1.002 and 0.999), every search the same. On the starting build it was 0.975 and 0.961 with one repeat. An earlier report put the memory held after 269 searches at 31.2 MiB with it against 28.0 without.
- Let the option floor serve Reversed Royalty too. Turning the floor off costs 9 to 10% on my mixed samples, so those games should gain something similar. It changes counters in some searches, so it is not the same search.
- At a quiescence node where no capture qualifies and nothing promotes, the generator is built only to find its bound below the capture band. Skipping it would need its counters imitated. I guess under 1%; I did not count how often it happens.
- Let the generator refer to the node's state instead of copying it: at most about 0.8%, and the caller must outlive it.


## boxes

The best-first step outside the judging is now much cheaper where positions are wide, and slightly cheaper elsewhere. On 41 self-play games I had not used before (1,210 searches of 300 nodes, switches R), the search takes 0.922 of the cycles [0.829, 0.983], median search 0.969; the old build against itself gave 0.995. The gain sits in a few very wide games: game 835 takes 0.62, 536 takes 0.58 and 29 takes 0.68, while most others are within a few percent of 1. Human positions gain about 1 to 2%, which is close to the noise. No timed search differed in turn value, bound, nodes, evaluations, generators, generator nodes or stops, under R or base at 300 nodes, or under R at 3,000 nodes on a small human sample.

What was wasteful, counted in game 33: each bound walked 57 boards although about 4 had changed since the last box; 98% of the scans for a board's best creation read the whole list and found none; and the queue (about 3,000 boxes on average) had a heap allocation for each box, so that freeing and copying boxes took about 8% of the time in the widest games.

The timings come from a busy shared machine: one batch had the old build 6% away from itself, and single-game figures move by several percent. Trust the sums with their intervals, not single games.

**The attack:** I could not make a search differ. The engine code is theirs unchanged. My one commit on top adds a test file, because their tests miss faults in the parts that both arms of their test share. The head is in SCRATCH/reuse2/s-boxes-break, and nothing is pushed.

**Speed.** The self-play gain is real: 0.920 [0.837, 0.983] on 40 games neither of us had used, against their 0.922. Their 1 to 2% on human positions did not show up: I got 1.001 under 50 boards and 1.005 from 50 to 99. At 3,000 nodes on 20 self-play games I saw no gain either: 0.995 [0.976, 1.016], from one repeat. So the change pays in wide self-play at short limits and costs nothing measurable elsewhere.

**Equality on recorded positions.** No count, value or bound differed in any of these:
- R at 300 nodes: 1,080 self-play and 935 human searches.
- R at 3,000 nodes: 262 self-play and 312 human searches.
- Base at 300 nodes: 439 self-play and 462 human searches.

Most recorded self-play games grow past 200 boards, many to nearly 400. No human position I looked for reached 200.

**Attack program.** I compiled it against the old and the new library and compared about 13,900 generators. It covers up to 230 timelines, five rulesets and five switch sets. Scores were all equal, near 1e12, or fractions. Budgets were by nodes, positions and bytes, with several generators alive at once and a run on three threads. Turns, scores, bounds, counters, memory counted and stops were all equal.

**Checked build.** I kept the old conditions beside the new ones, spoilt each box once it was taken, and turned on library assertions and undefined-behaviour traps. It raised nothing on 3,782 attack generators and 129 real searches.

**Reading.** The two cases I suspected can't happen. A box of no words is ruled out because a generator refuses a position with no board to play. A point left unset is ruled out because the range is checked again after every narrowing. Peak memory on four wide games is slightly lower: 65 against 67 MiB under R, and 88 against 92 under base.

**Faults put in on purpose: nine.**
- Their tests caught four.
- They missed three. My new test catches all three.
- One changes nothing, because of the parity of half-turns.
- One was noticed by nothing (see not_checked).

**Suites, switches off.** fractal-tests gave 515 ok and 25 fail: the base's list plus four new passes. t5d-tests gave 360 ok and 9 fail, as many as the base. Two gate_exe tests swapped places when run three at a time, and both pass alone. The docs check reports 0 problems. The copy check has no match in the changed files. The provenance check prints the same totals as the base.

**Kept:**
- 1. Each board's best option of each kind, the choice made, its packed form and the sums over boards are kept from the box read before; only boards whose words differ are read again. Used by best_in_range and narrow_range once a search has taken 32 boxes, as the older memo was. Replaces best_ranked and last_ranked_. (engine/src/hypercuboid.cpp (read_picks, read_pick, each_change, best_in_range, narrow_range)). Why nothing changes: Each board's answer is a function of its option set alone, and a changed board is read again from the same ranked list. The scan starts at the old place only when no option was added. The running sum is used only where all scores are whole numbers below 1e12, so it is exact; otherwise the sum is made afresh in board order. The plain loops stay as the reference, and a test holds the two equal.
- 2. Splitting a box makes one copy less and none for a part that is empty; the boards that changed are found a word at a time; a child's best point is copied in packed form; the step's clock and counter copies run only when PROTO_LOG is set; options that name no other board are skipped by a mask in hits_of. (engine/src/hypercuboid.cpp (subtract, mark, narrow_changed, keep_point, step_causes, hits_of)). Why nothing changes: The same boxes come out in the same order with the same words. The clock and counters fed only the PROTO_LOG line.
- 3. The queue's boxes live in blocks with a free list, the heap holds 24-byte places, and the step's working boxes are reused, so a box is no longer an allocation of its own. The queue's list and its first block are lent from the per-thread tables; a list of more than 16,384 places is let go. (engine/src/hypercuboid.cpp (BoxStore, Place, queue, take_best, push_rest), engine/src/small_words.hpp (assign from words)). Why nothing changes: The order compares the same bound, point and queueing number, and that order is total. The memory budget still counts a list of whole boxes that doubles when full (queue_room_), so memory stops fall where they did.
- 4. Creations early enough for a demand are read from a mask made once for each half-turn; most J6 chains are followed without noting them; the count in order_possible takes one pass instead of boards times boards; gains are sorted in place; a jump's halves hold their bit positions; plain loops use the branch mask. (engine/src/hypercuboid.cpp (is_early, first_early, j6_cycle_region, order_possible, best_in_range, narrow_changed)). Why nothing changes: Each is the same condition computed another way. The sort's comparison now names the board where the stable sort relied on the order of entry, so the result is the same.
- 5. A new test and a check in the checked build. (tests/test_boxes.cpp (two tests), CMakeLists.txt, engine/include/t5d/proto.hpp (rank_after, 32 as before), check_picks in engine/src/hypercuboid.cpp under T5D_REUSE_CHECK). Why nothing changes: Tests only; the default of rank_after is the old constant.

**Tried and dropped:**
- The heap as pointers into a std::deque of boxes: 0.955 [0.903, 0.992] in self-play against 0.968 for the step before it, but 0.986 against 0.981 in human positions under 50 boards. Dropped because freeing the deque's boxes took 4.5% of the time in wide games, and a deque allocates even when it stays empty. Blocks with a free list replaced it.
- Going further in human positions: stopped. What is left of this area there is about 4 to 5% of a search, spread over a dozen places of 0.2 to 0.9% each, so nothing in it is worth 2%.

**Other ideas:**
- Not tried, same search: build a child straight in its place in the queue's blocks, saving one copy of the words. Copying into the queue was 1.2% in the three wide games profiled.
- Not tried, same search: keep the first word of a box's best point in its place in the heap, so that ties in the bound are settled without reading the box. Taking the best box was 1.9% in those wide games.
- Not tried, same search: a lower rank_after than 32, so that the boards are kept sooner. It trades sorting each board's options against reading them afresh, and only a timing can tell.
- Would change the search: give a child its parent's bound and work out its own only when it is taken. Order among equal bounds, boxes taken and so the node count would change.


## needless

Two changes kept. Together they cut a 300-node search by 8 to 15% in self-play and by 9 to 10% in human games under 100 boards, with every counter, line and value unchanged.

1. `masks` gives most of it (6 to 14%). A quiescence node no longer lists every relation fact just to learn whether it has a capture and which enemy pieces are defended. It asks those two things directly, as bitboards, through the same scan.
2. `evals` gives about 2%. The evaluator keeps each evaluation's score and royal flags by position and does not make the same one twice.

Both are switches in the `facts` group of reuse.hpp, so R turns them on and base is unchanged. The gain on `masks` is larger than facts_of's 5.6% in the profile. I think the rest is the sorting and searching of the defended list, which `facts_of` does not include, but I did not separate it.

**Counts per search** (4 self-play games, 230 searches; then 48 human searches at 50 to 99 boards)
- **Evaluations made before in the same search:** 1.8% of 52,304; 10.6% of 13,682. A further 14% of the self-play ones had been made in an earlier search of the same game, but on small, cheap positions.
- **Moves counted, then the node cut before a generator was built:** none. The count is always followed by a build.
- **Check asked twice for one position:** 236 of 32,569 and 277 of 2,731. All check tests together cost 1.2% and 0.4%.
- **Generator whose first turn cuts:** 11,302 of 20,980 built; 1,533 of 3,236.
- **Turns pulled and never searched:** in self-play about 1,500 of 67,000, mostly the hint's own copy. In human games 4,816 turns were passed over as non-candidates (7.9% of that sample's time), nearly all at one position.
- **States copied and not used:** only the 885 hint replays, under 0.1%.

**The attack:** I found no search that differs, and the gain is real. All mends are in the checks, a comment and a new attack program; nothing a normal search runs was altered. Merge 84605f2, which is their 6b26322 plus one commit of mine, in SCRATCH/reuse2/s-needless-break.

**Reading the code**
- `masks`: the same scan walks the same lines. The boards has_capture() skips can only give `passed` facts, and a passed copy counts as its head as in the reference list.
- `evals`: the key leaves out one thing, the en-passant square of a past board, and no evaluation reads that. The rules are in the key as a 32-bit id of every option.
- Each Search owns its evaluator, so I see no threading fault. The store is a fixed 16,384 places (about 390 KB per evaluator) and does not grow.

**Equality on new positions: 0 differences**
- **300-node self-play:** 620 searches, 147 of them at 200 to 397 boards, under base, base with both switches, R, and R without them.
- **3,000-node self-play:** 340 searches under R, 128 at 200 boards or more, and 70 under base, 17 at 200 or more.
- **3,000-node human games:** 87 searches, up to 128 boards.
- **Against the start build:** the two timing batches never printed SEARCHED OTHERWISE.
- **My attack program** (fractal-needlessbreak; its references share no code with the scan):
  - 240,000 made-up positions on all board sizes and mixed rules, including 80,000 twins that differ only in what the key leaves out.
  - 4,859 positions around human and self-play turns, including mid-turn and passed ones, up to 529 boards.
  - 4,194 whole searches under all three relation scopes.
  - 8,000 changes of net that change the value, each followed by clear().

**Faults put in on purpose (8)**
- Their fractal-maskscheck caught 5: attacked pieces called defended, a passed copy not counted as its head, only the first board asked for a capture, royal flags not kept, and a past board taken for the latest.
- It missed 3. The wrong side's defended squares was caught by fractal-sets (45 of 45 searches) and by 2 suite tests. clear() keeping the evaluations, and a scope without defences treated as 'nothing defended', were caught by nothing they have. Mine catches all three.

**Timing**
- Self-play is confirmed, slightly better than they said: 0.839 and 0.830.
- Human games under 100 boards vary by sample: 6% in one batch, 9% in the other. I would say 6 to 9%, not 9 to 10%. Their figure under 50 boards came from a batch whose own noise was 0.979.
- At 100 to 199 boards it is about 5% on 17 searches, with the median search near 1%.

**Tests on the mended tree**
- 239 covering fractal-tests: with the switches off, the failures are all in the starting list; under R, none are new against the starting tree under R.
- check_docs: 0 problems. check_provenance: the same 106 failures as they report for the start. copy_check: no match in the files I checked for (needless_break, evaluator, relscan).

**Kept:**
- Switch `masks`: a quiescence node asks Evaluator::has_capture() and, if there is a capture, Evaluator::defended_on_heads(), which fills one 64-bit mask per latest board. It no longer calls facts_of(), sorts the defended squares and searches that list for each capture. facts_of() with defended_squares() stays as the reference, and as the path for rules the scan does not serve. (src/relscan.hpp (two visitors, AnyAttack and Defended, on the existing walks), src/evaluator.cpp, include/fractal/evaluator.hpp, include/fractal/relations.hpp (HeadSquares), include/fractal/search.hpp and src/search.cpp (DefendedSquares::heads, qnode), engine/include/t5d/reuse.hpp). Why nothing changes: The same scan code walks the same lines; only what is done with a hit differs. The capture answer is the same any-of over the mover's real attacks: only boards where it is the mover's turn can give a fact that is not `passed`, and those are the boards walked. A defended square is the same set membership (timeline, half-turn, square). The equality is tested against the copied relation_facts, square by square.
- Switch `evals`: Evaluator::read() keeps the score and two royal flags of each evaluation in 16,384 places of 24 bytes or less, compares the whole position key, and makes an evaluation only when none is kept. One that is found still counts as an evaluation in the search and in the evaluator's stats, with its own count `readings_kept`. Evaluator::clear() empties the store. (src/evaluator.cpp, include/fractal/evaluator.hpp, src/search.cpp (Search::evaluate), engine/include/t5d/reuse.hpp). Why nothing changes: An evaluation is a function of the position, the rules, the net and the scope. Net and scope are fixed for an Evaluator, and the key holds the position and the ruleset. Only a 64-bit key collision could change an answer, the risk the transposition table already takes. The list of facts is not read after it: the store is used only under `ask`, where the one node that needs facts asks for them separately.

**Tried and dropped:**
- Reading the defended squares only when some capture is worth less than its attacker (22% of self-play and 13% of human capture nodes have none): 0.976 against 0.973 without it in self-play, lost in the noise; about 0.5% at most by its own cycles. It also rested on the generator never asking about a move outside the list.
- Aiming the defence walks at the boards some capture asks about: the reading fell from 1.9% to about 1.5% of a self-play search and from 1.7% to 1.4% in human games. Not worth about 50 lines.
- A store of has_capture, in_check or the move list by position: repeats are too few. The move lists of repeated quiescence nodes cost 0.15% in self-play and 0.75% in human games, and repeated check tests under 0.05%.
- Removing copied states in the hint replay: 885 replays in 230 searches, and replays do not show in the profile. Not built.
- Scoring once what the exchange test refuses: the separate pass that counts refusals is 0.13% in self-play and 0.2% in human games. Not built.

**Other ideas:**
- Don't build a generator when no capture passes the exchange test: 782 of 9,929 quiescence generators in self-play (1.05% of the time for building alone, more with their move counts), 52 of 2,469 in human games. The turn and value would be the same, but the generator count changes.
- Use the royal flag under rules other than the defaults: 30,952 of 32,569 check tests in self-play are asked only because that game's rules are not the defaults (1.2% of the time). It needs a proof that the scan covers every check under those rules, and the spec says default rules only. The null move is off in those games for the same reason, which may matter more than the time.
- Evaluations made at inner nodes for reverse futility: 6,439 weighed and 0 cuts in self-play, 257 weighed and 12 cuts in human games. These are 12% of self-play evaluations. This is with the bootstrap net, so it says nothing about a trained one; worth counting again once there is one.
- Quiescence nodes searched again at the same position: 354 of 2,469 generators in the human sample, 1 to 3% in self-play, about 5% of human time before this change. Using the table below the quiescence root, or keeping the turns a generator gave, would save it but changes node or generator-node counts.
- Candidate limit: at one human position the generator gave thousands of turns that were all passed over as non-candidates (4,816 turns, 7.9% of the sample's time) because a hinted sub-move might still be left. A bound that says no hinted turn is left would end it; it changes generator nodes.
- The generator's memory pool holds at most 1 MB. In heavy self-play games it overflows and blocks go back to the system (game 233: about 55,000 blocks in two searches, 3.7% of the time for the frees alone). A larger bound, or the allocator the s-alloc clone is trying, should remove that; not tried here.


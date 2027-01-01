# G1a: the copy check for the engines the harness doesn't pin

Decision NR8 (G1a ruling 4, spec §3.5) asks for a Fractal-owned copy check under `tools/`, in place before part b's first commit: the tree held against Stockfish, YaneuraOu, Lc0, KataGo, dlshogi and the parts of Temporal-5D that §3.2 leaves out, from pinned sources in a cache outside the tree that only the tool reads, matching exact lines and runs of tokens with identifiers ignored, with any commit a reading pass opens checked too. This report gives the tool, what it found on the tree as it stands, and what was done about each match.

**Result.** `python tools/copy_check.py` is in place, with its tests, and runs in CI as a job of its own. On the tree it found seven matches on six pieces of code. Three were helper functions in Fractal's own bench tools that equalled helpers in Temporal-5D's uncopied tools; they are rewritten. One is a formula and one a procedure that fractal-bench shares with Temporal-5D's bench on purpose; one is MD5's table of constants. Those three are waived with their reasons and are in the rulings below.

**Who decided what.** On 2 December the owner told the session: "whenever you have a question that you would normally ask me or want to edit the spec doc spawn an agent and ask it the question or consult it if you should edit the spec doc and if it says yes get that agent to do the edit." The questions this change raised went to a delegated agent under that instruction, which also made the eighth revision of the spec and the register. Its decisions are marked **(delegate)** below and listed again at the end, so that the owner can reverse any of them. One question, on the commits the ideas pass of 1 December opened, it held for him.

## What the tool does

- **Sources.** `tools/copy_check.toml` pins each engine at a commit. The tool fetches each into a cache outside the repository (the user's cache directory, or `FRACTAL_COPY_CHECK_CACHE`), holds the cache to the pinned commit, and refuses a cache inside the repository.
- **Nobody reads the sources.** The tool prints where a match is, in our file and in theirs, and never a line of theirs. I did not open the cache, and no agent should.
- **Three kinds of match:**
  - **lines:** six consecutive lines of logic, compared without comments or spacing;
  - **line:** one line of logic of 100 characters or more;
  - **tokens:** a run of 60 tokens with every identifier ignored, so that a paste with the names changed is found.
- **An exact match is reported whoever else holds it (delegate).** One engine often carries another's code, and a paste of the text is still a paste. It is reported against the first source that holds it, with the other engines named.
- **What is not a match:**
  - a run of tokens that two or more engines share with the tree, which is idiom as often as not; several pinned commits of one engine count as that one engine. On this tree there is none (below);
  - a run of tokens that only repeats one short pattern, such as a list of fields or of calls, which says nothing once its names are gone;
  - in a file copied from Temporal-5D, text Fractal has not changed: only what Fractal changed there is held against Temporal-5D's uncopied parts.
- **Waivers.** A match that is not a copy is excused in `tools/copy_check.toml` by the id the tool prints, with a reason. The id names the kind of match, the file and the matched lines as they stand, so it stops excusing them when they change. A waiver that excuses nothing, or gives no reason, fails the run.
- **The harness is left out.** The tool reads nothing under the directory that holds the pinned submodules. The boundary forbids it, NF12 is about the engine, its tools, its tests and its trainer, and the harness has a copy check of its own. `harness.py boundary` refused the first version of the tool for naming that directory, so the tool knows it by what it holds and never by name. Nothing under `oracles/` changed.

## The pins

| Engine | Commit | Why this commit |
| --- | --- | --- |
| Stockfish | `96b1f64e` | Its default branch on 2 December 2026 |
| YaneuraOu | `550a822a` | The same |
| Lc0 | `fd41ee6b` | The same, and the head the ideas pass of 27 November read |
| KataGo | `1adb3431` | Its default branch on 2 December 2026 |
| dlshogi | `11ef1162` | The same |
| Temporal-5D | `03eca7a2` | The commit of the copy (cited as `c8a9c49` before its history was rewritten; the tree is the same). Only the 157 source files that `PROVENANCE.md` does not list as copied are read |
| Stockfish, YaneuraOu, dlshogi, KataGo | `88337401`, `26687082`, `1535960d`, `864d4448` | The heads the ideas pass of 27 November read |
| nnue-pytorch, bullet | `0a71e649`, `5d701776` | The same pass |
| Viridithas, PlentyChess, Reckless, Stormphrax, Pawnocchio | `495d5d65`, `fb2e2b2b`, `8d7d1dd8`, `2b33a5c9`, `bd860905` | The same pass |

- **"Any commit a reading pass opens is checked too."** The pass of 27 November read commit notes, release notes and documents, and opened no engine source file (`docs/gates/ideas-2026-11-27.md`). The head of each project it read is pinned all the same, 11 pins. The single commits its note links to are not pinned one by one: each is an ancestor of a pinned head. That is in the rulings.
- **Stockfish at `sf_19`** (`edb0d9db`) is pinned too **(delegate)**: spec §13.4 links Stockfish's `full_threats.cpp` at that tag, and G0 drew on what that file does. It added no match.
- **The pass of 1 December** read ftxi's and Kairos's branches. Those are the harness's engines, and this tool may not name them. But the harness pins other commits of both (ftxi at v0.5.2, `e6cf824`; Kairos at `8bfea4a6`), and the pass opened source at commits it does not pin: the names and values of Kairos's search constants on `main` at `5081bb2`, the comment lines of the patches on its `sprt` branch at `49beeef`, and the design of ftxi's new engine files on `playground` at `eb2b6bd` and `ce142ff` (`docs/gates/ideas-2026-12-01.md`). Neither check holds those commits. That is held for the owner (ruling 4).
- **Cost.** The 18 checkouts take about half a gigabyte of cache and about a minute to fetch. A run from the cache takes about 35 seconds.

## What it found on the tree

Seven matches on six pieces of code (one piece matched twice, by its lines and by its tokens), in the 141 source files the repository held outside the harness when the tool was first run. The tree as committed holds 147: item 1's five files and the labels tool joined it afterwards, and they add no match ("Checks", below).

| Our file | Their file | What matched | Settled by |
| --- | --- | --- | --- |
| `tools/bench/fractal_bench.cpp`, `trim` | Temporal-5D `engine/tools/t5d_bench.cpp` | 6 lines of logic; 122 tokens | Rewritten |
| `tools/bench/fractal_bench.cpp`, `percentile` | Temporal-5D `engine/tools/t5d_scan6bp.cpp` | 65 tokens | Rewritten |
| `tools/bench/fractal_legality.cpp`, the command-line loop | Temporal-5D `engine/tools/t5d_hunt_truth.cpp` | 76 tokens | Rewritten |
| `tools/bench/fractal_bench.cpp`, `class_seed` | Temporal-5D `engine/tools/t5d_bench.cpp` | 61 tokens | Waived |
| `tools/bench/fractal_bench.cpp`, the seeded shuffle of a base position's moves | Temporal-5D `engine/tools/t5d_bench.cpp` | 110 tokens | Waived |
| `engine/src/md5.cpp`, the table `kT` | KataGo `cpp/core/md5.cpp` | 129 tokens | Waived |

- **None is in the engine's own logic.** Six are in Fractal's two bench tools, written in Phase 0, and one is in a copied file's table of constants.
- **The three rewritten** are small helpers: a string trim, a nearest-rank percentile and the loop that reads a command line. Temporal-5D's tools of that name are among the files §3.2 leaves out, and fractal-bench's header says "no tool of Temporal-5D's is copied here". I cannot tell from our side whether they were typed from those files or written the same way twice by the same hand, and the rule does not ask: the text was the same, so it is written again.
  - `trim` and `percentile` were held equal to what they replaced on 200,000 random strings and 200,000 random samples with ties: 0 differ.
  - The command-line loop takes the same options in the same order. Built with warnings as errors, it refuses a missing value, an unknown option and a missing `--records` with the messages it gave before, and `--verify` and `--ceilings` print what they printed with the old loop: 0 differences, and 2.15 and 40.82 on the records of entry 9.
- **The two waived in fractal-bench** are definitions, not helpers. Entry 1 of `docs/MEASUREMENTS.md` measures "Temporal-5D M9's definition" so that its rates compare with M9's: the seed of game g of a class is `1 + 1,000,003 N + 10,007 T + 37 g`, and the timed stream is a base position's moves in a seeded shuffle. The same positions need the same formula and the same steps, so writing them otherwise would change the text and not the fact. They are waived with that reason.
- **MD5's table** is the 64 constants of RFC 1321, section 3.4. Every implementation holds them in that order. The file is copied from Temporal-5D and its header cites the RFC.
- **Before the filters** the first run printed 96 matches, nearly all of them runs of tokens that only repeat a pattern: a list of `int x = 0;` fields against an OpenCL header, a chain of `a.x == b.x &&` against a DirectX header. That is what the repetition rule is for.

## Tests

`tools/tests/test_copy_check.py`, 20 cases, on made-up sources: nothing is fetched and no engine's code is read. They hold that a paste is found through spacing and comments; a paste with the names changed is found by its tokens; code of our own is not; five lines and 59 tokens are under the limits and six and 60 are not; one long line is found; a run of tokens two engines share is nobody's, an exact match is reported whoever else holds it, and two commits of one engine are one owner; Python is read; a run that only repeats itself is no token match; a copied file is held only to what Fractal changed in it; a waiver excuses its match only while the lines stand, and a stale or reasonless one fails the run; a source that cannot be read, a cache holding another commit and a cache inside the repository each fail the run; the directory with the submodules is left out, and submodules under a second directory fail the run; and a match never prints the source's text.

**Faults planted in the tool, each shown to fail a case (18):** identifiers not ignored; comments read as code; a run of tokens two engines share reported; a shared exact match left out; two commits of one engine taken for two owners; submodules under a second directory let pass; a repeating run kept; copied text held against its source; a waiver that excuses nothing let stand; a waiver with no reason excusing; `--offline` fetching all the same; the cache allowed inside the repository; the line limit one too high, and one too low; the token limit one too low; no long line long enough; the cache's commit not held to the pin; the source's copied files read too.

## What it cannot see

- **An idea retyped in other words.** A port that changes the structure passes. The written rule and the reader stay the check on that.
- **Short copies.** Five lines, or 59 tokens, pass.
- **A paste with its names changed of code two pinned engines share.** Its lines no longer match, and its tokens are held to be idiom.
- **Engines that are not pinned.** A pin is added when a reading pass opens a project.
- **The harness's side.** Its own check covers the five engines it pins, by exact lines only.
- **The harness's own files.** This tool leaves `oracles/` out, and the harness's own check skips the harness's files, so the harness's code is held against no engine by either **(delegate)**. 67 of its 69 code files are copied from Temporal-5D; the other two are `variant_header.py` and its test. Closing the gap would be a change to the harness's own check, the owner's to ask for.
- **The commits the pass of 1 December opened** on ftxi's and Kairos's branches, which neither check holds (above; ruling 4).

## What the delegate's decisions asked for, and what was done

1. **An exact match is reported whoever shares it** **(delegate)**. Done: a piece of kind `lines` or `line` that two or more engines hold is reported against the first source that holds it, and the finding names the others. The old case is held to token runs, a new case holds that a shared exact match is reported, and the fault "a shared exact match left out" fails it.
2. **Token runs that two engines share** **(delegate)**. The tool was run once with that rule off, from a scratch copy that is not committed. The result is the same: no run of tokens on this tree is shared by two engines, so the rule hides nothing today. It stays for token runs, and what it could hide is under "What it cannot see".
3. **The `sf_19` pin** **(delegate)**. Done, as `stockfish-19` with `engine = "stockfish"`. The check finds nothing new with it.
4. **Two things the delegate named as optional,** both done: submodules under more than one top-level directory fail the run, since each such directory would be left out of the check without a word; and the converter of the labels change says what to do when `variants.tsv` is missing.

Done by the delegate in this change: `AGENTS.md`'s waiver sentence and its sentence on the harness's engines (ruling 7), and fractal-bench's header, which now says that `class_seed` and the stream's shuffle take the steps of Temporal-5D's bench and are waived (ruling 1). The header is a comment; the waivers' ids hold the matched lines, which did not change.

## Checks

Run on the tree that holds this change, the copy check and the eighth revision together, on top of item 1 (`86d1fd6`).

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | The two bench tools rebuilt, warnings as errors; nothing else changed |
| The copied suite | "total 366 0 3 (369 selected, 19.3 s)"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "total 54 0 0"; "inventory: 6 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 178 unchanged, 43 changed as recorded, 8 of Fractal's own in the copied trees, 0 failing" |
| `tools/check_docs.py` | "0 problem(s)" |
| `python -m unittest discover -s tools/tests` | "Ran 20 tests", "OK" |
| `tools/copy_check.py` | "147 files of this repository against" 18 sources; "0 match(es) to settle, 3 waived; 0 run(s) of tokens shared by two or more engines and 27 inside copied text left as it was, not reported" |
| `tools/t0db_labels.py --exe build/engine/t5d-gate` | "761 games replayed in full; 715 replay to the end as Standard - Turn Zero; 18 replay to the end under another set-up; 28 under none"; "variants.tsv: as recorded (18 games), and each replays to the end as the converter writes it" |
| `harness.py verify` | All eight sections "ok", the boundary among them; the 55 notes on the release tier, as before |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined" |
| `fractal-legality --verify`, on the relabelled records and on the records as the source labels them | "23308 positions ... 0 difference(s)" and "22761 positions ... 0 difference(s)" |
| `fractal-legality --ceilings` | Relabelled: "build 2.15 ... ceiling 4.00: ok", "K turns 40.81 ... ceiling 45.00: ok". As the source labels them: 2.15 and 40.82 |
| `fractal-bench --quick --sections mate --no-pin` | Ran to the end, as CI runs it |
| `harness.py gate --tier nightly` | "oracle layer [nightly]: ok"; "engine differential: PASSED"; "0 declined"; 1,640 s. It gates Defended Pawn, Half Reflected, Reversed Royalty and Two Timelines, as after the corpus change, and not Turn Zero, for the same reason |

- **Not run again:** the harness's selftest. Nothing under `oracles/` changed, and CI runs it on the push.
- **After the last edits to the documents,** `check_provenance`, `check_docs`, the copy check, the labels check, `verify` and the commit tier were run once more on the finished tree, with the same results.

## Decisions a delegate made

Each was made under the owner's standing instruction of 2 December, quoted above, and each can be reversed.

1. **The two M9 waivers stand** (`class_seed`, the stream's shuffle), with no row in `PROVENANCE.md`. The same positions need the same steps, so a rewrite would change the text and not the fact: a restructuring that hides the dependency, which `AGENTS.md` refuses at the boundary. A row in `PROVENANCE.md` would list as copied a part of Temporal-5D that §3.1 did not copy. fractal-bench's header now says what the two pieces are.
2. **MD5's table waived** as RFC 1321's 64 constants, in the RFC's order. Only the table matched KataGo, not the code around it, and the file's header cites the RFC.
3. **The three helpers rewritten,** and nothing more recorded than this report and the check that they behave the same. A rewrite from the idea is what the rule asks; the old headers' "nothing is copied" is true again, and no figure moves.
4. **The heads of the 27 November pass are enough,** and its 19 single commits are not pinned one by one: it read their notes, not their source, and each is behind a pinned head. **One pin is added,** Stockfish at `sf_19`, because spec §13.4 links a source file at that tag and G0 drew on it. The links to dlshogi's and YaneuraOu's source at `master` name no commit; the pinned heads are the nearest known.
5. **The harness left out,** as the boundary requires: it forbids code outside `oracles/` to read anything under it, and NF12 names the engine, its tools, its tests and its trainer. The gap this leaves, the harness's own files held by neither check, is under "What it cannot see"; 67 of its 69 code files are Temporal-5D's.
6. **The thresholds accepted.** The two line limits are the harness's, and the token limits are set where the tests' pastes are caught and this tree gives no noise.
7. **What two engines share is reported when it matches exactly,** and may go unreported only as a run of tokens, and only if a run with the rule off shows those to be idiom. YaneuraOu carries much of Stockfish's code, so the rule as written would hide a paste of Stockfish's own text; an exact match of six lines or one long line is seldom idiom.
8. **`AGENTS.md`'s bullet and checklist line accepted, with two sentences changed:** a waiver is for text that is not a copy, or for a definition of Temporal-5D's that a measurement must reproduce, and not only for a coincidence, so that the rule matches the waivers it has; and a commit of an engine the harness pins goes in the gate report, since the toml may not name it.
9. **The CI job accepted.** It runs the same way on the desktop, fetches public repositories that are not oracles, from a file that names no oracle, caches them, and runs the tool's tests first.
10. **The register's open item closes** with this change, and a narrower one takes its place: the commits of the pass of 1 December. Part b needs the check in place, and it is.
11. **The eighth revision** of the spec and the register, made with the labels report (`docs/gates/G1a-spec-revision-8.md`). §3.5 and §14.2 still had the check to come.

## Rulings needed

Rulings 1 to 3, 5 to 7 and the first part of 4 were decided by a delegate, for the owner to confirm or reverse, and ruling 8 is the revision it made. The second part of ruling 4 is held for him. None blocks part b's first commit.

1. **The two waived definitions in fractal-bench** (`class_seed`, the seeded shuffle). They reproduce Temporal-5D's M9 stream on purpose. **Decided (delegate):** the waivers stand, with no `PROVENANCE.md` row; fractal-bench's header says what they are.
2. **MD5's table,** waived as RFC 1321's constants. **Decided (delegate):** confirmed.
3. **The three helpers rewritten.** fractal-bench's header said no tool of Temporal-5D's was copied; three helpers in the two bench tools were the same text as helpers in its uncopied tools. They are rewritten and behave the same. **Decided (delegate):** the right settlement; nothing more to record.
4. **Which commits a reading pass "opens".**
   - **The pass of 27 November. Decided (delegate):** the 11 heads are enough, and its 19 single commits are not pinned; Stockfish at `sf_19` is added, since §13.4 links its source there.
   - **The pass of 1 December. Held for the owner; ruled on 1 January 2027: (a)** ([search-changes-2026-12-31-rulings.md](search-changes-2026-12-31-rulings.md), ruling 4). It opened source on Kairos's `main` at `5081bb2` and `sprt` at `49beeef`, and on ftxi's `playground` at `eb2b6bd` and `ce142ff`. The harness pins other commits of both and checks only those; this tool may not name them. The ways out touch the harness, or the boundary rule: (a) the harness's own check also reads the commits a reading pass opened on its engines, a change under `oracles/`; (b) a waiver in `oracles/gate.toml` lets this tool name them; (c) the gap stays, recorded, and part c's search code, where that pass's ideas land, is written from the notes alone, as it must be anyway. Meanwhile nothing from that pass is in the code, and its ideas are for part c and after.
5. **The harness left out of this check.** NR8 says "compares the tree"; the boundary says nothing outside the harness reads it. **Decided (delegate):** accepted; the gap is recorded under "What it cannot see", and closing it is a change to the harness's own check, if the owner asks for one.
6. **The thresholds:** 6 lines, 100 characters, 60 tokens, and a run needing 40 different four-token sequences in its 57. The first two are the harness's; the last two are set from this tree, where they leave no noise and still catch the pastes of the tests. **Decided (delegate):** accepted. What two engines share is reported when it matches exactly; token runs only may stay unreported, and the run with the rule off found none on this tree.
7. **`AGENTS.md`** gains a bullet on the tool and a line in the list of checks. **Decided (delegate):** accepted, with the two sentences changed as above. The CI job is accepted too.
8. **The eighth revision** of the spec and the register, made by a delegated agent (`docs/gates/G1a-spec-revision-8.md`). **Recommended:** confirm, or say what to change.

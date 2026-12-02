# G1a: the corpus check's time

When the oracle corpus grew from 41 records to 768, the harness's corpus check went from about 2 seconds to about 42 (`docs/MEASUREMENTS.md` entry 8), because it asked git four questions about every pinned record, each a process of its own. `verify` and every gate run make that check, and the harness's selftest makes it many times. The corpus report left the fix owed as the next change (`docs/gates/G1a-corpus-recorded.md`). This is it.

**Result.** The check asks git once a pinned source and takes 0.2 seconds. What it finds is unchanged.

| | Before the corpus grew | After it | With this change |
| --- | ---: | ---: | ---: |
| The corpus check alone: git launches | 158 | 3,066 | 12 |
| The corpus check alone: time | 2.0 to 2.3 s | 41.5 to 42.1 s | 0.2 s |
| `harness.py verify` | not timed | 54 s | 11 s |
| `harness.py gate --tier commit` | 33 s | 73 s | 30 s |
| `harness.py selftest` | 459 s, 687 tests | 1,091 to 1,470 s, 697 tests | 449 s, 705 tests |
| `harness.py gate --tier nightly` | about 7 minutes | 1,640 to 1,659 s | 1,605 s |

The first two columns are entry 8's; the third is entry 11's.

## What changed

- **`gitutil.read_blobs`** (new, in a copied file): reads many blobs in one run of `git cat-file --batch`. What the repository does not hold as a blob, a missing name or a tree, is left out for the caller to ask about by itself.
- **`corpus.verify` and `corpus.verify_excluded`** ask each pinned source once whether it is checked out and has its locked commit, list its tree once, and read every record's blob in one run. Each record was asking all four of git by itself.
- **The findings are git's own answers, as before.**
  - A path the listing lacks (no such file, or a directory), a source that is not readable and a blob that is no blob are still asked of git one by one, so each of those gives the finding it always gave.
  - Nothing is kept from one check to the next: what one check learned of a source is gone when it returns.
- **A test helper** in the copied `test_export_form.py`, `readable()`, asked each record whether its source was checked out. It asks each source once. No assertion changed.
- **Not changed:** how a gate run or a recording reads the records it feeds (`corpus.feed`), which is still one run of git a record. At the 13.5 ms a launch that entry 8's figures give, that is about 10 seconds for each reading of all 768 records, in a tier that takes 27 minutes. It was not timed apart from the tier, and it is left as it is.

Nothing a golden file's signature holds is touched (no adapter, no driver), so nothing was recorded again.

## Tests

`oracles/tests/test_corpus_batch.py` (new, Fractal's own), eight cases:

- each blob is read as git gives it one by one, in one run of git, and none in no run;
- what is no blob is left out and does not shift the blobs after it;
- the launches do not grow with the records, nor with the number of different files;
- the exclusions take one listing too;
- the odd answers are git's own: a path that is a directory, a manifest that pins a tree as its blob, a missing path among right ones, an `also_at` at another path;
- nothing is remembered from one check to the next: a source that moves on is read at its new commit;
- the whole corpus is checked in a few runs of git, with no finding (needs the checkouts).

**Faults planted, each shown to fail a case:**

| Fault | Caught by |
| --- | --- |
| The blobs are not read together | the launches case; the whole-corpus case |
| The listing is not used: git is asked a path at a time | the same two |
| A path the listing lacks is taken to be missing | the odd answers |
| What a check learned is kept for the next | nothing is remembered; the odd answers |
| The exclusions ask git one by one | the exclusions case |
| `read_blobs` keeps what is no blob | what is no blob; the odd answers |
| `read_blobs` does not step over what is no blob | what is no blob |
| `read_blobs` takes one byte too many | five cases |
| `read_blobs` asks git even for nothing | the one-run case |

The first two were caught only by the whole-corpus case at first, which needs the checkouts. The launches case now also uses four different files, and catches both without them.

## Checks

| Check | What it printed |
| --- | --- |
| `cmake --build build/engine` | "ninja: no work to do." Nothing of the engine changed |
| The copied suite | "total 366 0 3"; "inventory: 29 suites as recorded (t5d-tests.tsv)" |
| Fractal's suite | "total 54 0 0"; "inventory: 6 suites as recorded (fractal-tests.tsv)" |
| `tools/check_provenance.py` | "221 copied files; 177 unchanged, 44 changed as recorded, 9 of Fractal's own in the copied trees, 0 failing". It was 178, 43 and 8: `gitutil.py` is now changed, and the new test file is Fractal's own |
| `tools/check_docs.py` | "0 problem(s)" |
| `tools/copy_check.py` | "0 match(es) to settle, 3 waived", over 147 files as before: it does not read the harness's directory, which the boundary check's own copy check covers (`verify`) |
| `harness.py selftest` | "Ran 705 tests in 449.353s", "OK (skipped=5)" |
| `harness.py verify` | All eight sections "ok"; 11 s |
| `harness.py gate --tier commit` | "oracle layer [commit]: ok"; "engine differential: SMOKE TEST - PASSED"; "0 declined"; 30 s |
| `harness.py gate --tier nightly` | "oracle layer [nightly]: ok"; "engine differential: PASSED"; "0 declined"; 1,605 s. It gates the same four rulesets as before |

- **The corpus check on the real corpus, counted directly:** 768 records, 0 findings, 12 git launches, 0.20 s; the 69 exclusions, 0 findings, 3 launches, 0.04 s.
- **The test modules that use the check** (`test_corpus`, `test_export_form`, `test_variant_header`, `test_corpus_batch`, `test_lockfile`, `test_baseline`): 89 tests pass.

## Rulings needed

None. The corpus report's delegate ruled this fix as the next change, and it changes no answer of the harness's.

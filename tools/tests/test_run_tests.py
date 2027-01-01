"""Tests of tools/run_tests.py's --skip-suite: a suite left out of a run, and the inventory that
must say so; and of the program's lines passed through as they arrive.

For --skip-suite the test program is stood in for: `run` is replaced by a function that answers
--list and reports "[ ok ]" for every test it is asked to run, and records what it was asked.
For the lines passed through, the stand-in is a real process: a Python script, written to a
temporary directory, that the tool starts through its own `run` (subprocess.Popen is pointed
at the script). The suites are made-up source files in a temporary directory. Run:
python -m unittest discover -s tools/tests (the copy check's CI job runs it so), or
python -m unittest tools/tests/test_run_tests.py.
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import re
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

TOOL = Path(__file__).resolve().parent.parent / "run_tests.py"
spec = importlib.util.spec_from_file_location("run_tests", TOOL)
run_tests = importlib.util.module_from_spec(spec)
sys.modules["run_tests"] = run_tests
spec.loader.exec_module(run_tests)

# Three suites: two that run threads in the story the option is for, one that does not.
SUITES = {
    "test_alpha.cpp": ["alpha_one", "alpha_two", "alpha_three"],
    "test_beta.cpp": ["beta_one", "beta_two"],
    "test_gamma.cpp": ["gamma_one", "gamma_two", "gamma_three", "gamma_four"],
}
EVERY = [n for names in SUITES.values() for n in names]


class FakeProgram:
    """Stands for the test program: answers --list, passes whatever it is asked to run."""

    def __init__(self, listed=None, failing=()):
        self.listed = list(EVERY if listed is None else listed)
        self.failing = set(failing)
        self.calls: list[list[str]] = []

    def __call__(self, exe, args):
        self.calls.append(list(args))
        if "--list" in args:
            return subprocess.CompletedProcess([exe, *args], 0, "\n".join(self.listed) + "\n", "")
        fragments = [a for a in args if not a.startswith("--")]
        ran = [n for n in self.listed if not fragments or any(f in n for f in fragments)]
        out = "".join(f"[{'FAIL' if n in self.failing else ' ok '}] {n}\n" for n in ran)
        return subprocess.CompletedProcess([exe, *args], 0, out, "")

    def runs(self) -> list[list[str]]:
        """The calls that ran tests (not --list)."""
        return [c for c in self.calls if "--list" not in c]

    def asked(self) -> set[str]:
        """Every test the program ran, over all calls."""
        ran: set[str] = set()
        for c in self.runs():
            fragments = [a for a in c if not a.startswith("--")]
            ran |= {n for n in self.listed if not fragments or any(f in n for f in fragments)}
        return ran


class SkipSuite(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        self.tests = self.dir / "tests"
        self.tests.mkdir()
        self.write_suites(SUITES)
        self.exe = self.dir / "fake-tests"
        self.exe.write_text("", encoding="utf-8")
        self.inventory = self.dir / "inventory.tsv"

    def write_suites(self, suites):
        for name, tests in suites.items():
            (self.tests / name).write_text("".join(f"TEST({t}) {{}}\n" for t in tests), encoding="utf-8")

    def main(self, program, *args):
        """Runs the tool's main; returns (exit status or SystemExit's code, what it printed)."""
        argv = ["run_tests.py", "--exe", str(self.exe), "--tests-dir", str(self.tests), *args]
        out, err = io.StringIO(), io.StringIO()
        with mock.patch.object(run_tests, "run", program), mock.patch.object(sys, "argv", argv), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            try:
                status = run_tests.main()
            except SystemExit as e:
                status = e.code
        return status, out.getvalue() + err.getvalue()

    def record(self, *skips):
        """Records the inventory with these suites left out."""
        args = [a for s in skips for a in ("--skip-suite", s)]
        status, text = self.main(FakeProgram(), "--inventory", str(self.inventory), "--write-inventory", *args)
        self.assertEqual(status, 0, text)

    def test_a_suite_left_out_is_never_run_and_counts_all_skipped(self):
        self.record("test_gamma.cpp")
        program = FakeProgram()
        status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 0, text)
        # Not one of the suite's tests reached the program, by any fragment.
        self.assertEqual(program.asked(), set(SUITES["test_alpha.cpp"]) | set(SUITES["test_beta.cpp"]))
        self.assertTrue(program.runs())
        for call in program.runs():
            self.assertFalse(any(a.startswith("gamma") for a in call), call)
        self.assertRegex(text, r"test_gamma\.cpp\s+0\s+0\s+4")
        self.assertRegex(text, r"test_alpha\.cpp\s+3\s+0\s+0")
        self.assertRegex(text, r"total\s+5\s+0\s+4\s+\(9 selected")
        self.assertIn("left out test_gamma.cpp: 4 tests (--skip-suite)", text)
        self.assertIn("inventory: 3 suites as recorded", text)

    def test_write_inventory_records_a_left_out_suite_as_zero_passed(self):
        self.record("test_gamma.cpp", "test_beta.cpp")
        lines = self.inventory.read_text(encoding="utf-8").splitlines()
        self.assertEqual(lines, ["test_alpha.cpp\t3\t0", "test_beta.cpp\t0\t2", "test_gamma.cpp\t0\t4"])

    def test_an_unknown_suite_is_an_error_before_anything_runs(self):
        self.record("test_gamma.cpp")
        program = FakeProgram()
        status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_delta.cpp")
        self.assertNotIn(status, (0, None))
        self.assertIn("--skip-suite test_delta.cpp: no selected test", str(status) + text)
        self.assertEqual(program.runs(), [])

    def test_dropping_a_skip_fails_before_anything_runs(self):
        # The inventory was recorded with two suites left out; the command names one.
        self.record("test_gamma.cpp", "test_beta.cpp")
        program = FakeProgram()
        status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 1, text)
        self.assertIn("INVENTORY  test_beta.cpp: recorded 0 passed, 2 skipped; this run 2 passed, 0 skipped", text)
        self.assertIn("nothing was run", text)
        self.assertEqual(program.runs(), [])

    def test_adding_a_skip_the_inventory_does_not_hold_fails_before_anything_runs(self):
        self.record("test_gamma.cpp")
        program = FakeProgram()
        status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp",
                                 "--skip-suite", "test_alpha.cpp")
        self.assertEqual(status, 1, text)
        self.assertIn("INVENTORY  test_alpha.cpp: recorded 3 passed, 0 skipped; this run 0 passed, 3 skipped", text)
        self.assertEqual(program.runs(), [])

    def test_a_suite_absent_from_the_inventory_fails_before_anything_runs(self):
        self.record("test_gamma.cpp")
        # The build gains a suite that neither the command nor the inventory names.
        self.write_suites({"test_epsilon.cpp": ["epsilon_one"]})
        program = FakeProgram(listed=[*EVERY, "epsilon_one"])
        status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 1, text)
        self.assertIn("INVENTORY  test_epsilon.cpp: recorded absent; this run 1 passed, 0 skipped", text)
        self.assertIn("nothing was run", text)
        self.assertEqual(program.runs(), [])

    def test_a_failing_test_still_fails_the_run_and_the_inventory(self):
        self.record("test_gamma.cpp")
        program = FakeProgram(failing={"beta_two"})
        status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 1, text)
        self.assertIn("FAILED  beta_two (test_beta.cpp): fail", text)

    def test_the_option_needs_an_inventory_and_is_not_for_long_runs(self):
        program = FakeProgram()
        status, text = self.main(program, "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 2, text)
        self.assertIn("--skip-suite needs --inventory", text)
        status, text = self.main(program, "--inventory", str(self.inventory), "--long", "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 2, text)
        self.assertIn("not with --long", text)
        self.assertEqual(program.calls, [])

    def test_without_the_option_the_program_runs_with_no_selection(self):
        status, text = self.main(FakeProgram(), "--inventory", str(self.inventory), "--write-inventory")
        self.assertEqual(status, 0, text)
        program = FakeProgram()
        status, text = self.main(program, "--inventory", str(self.inventory))
        self.assertEqual(status, 0, text)
        self.assertEqual(program.runs(), [[]])  # exactly as before: no fragment, no flag
        self.assertNotIn("left out", text)
        self.assertRegex(text, r"total\s+9\s+0\s+0\s+\(9 selected")

    def test_the_skip_list_of_the_copied_suite_is_added_to_and_never_changed(self):
        # The copied suite's own skip list stands beside the suites left out, and a run does
        # not write into it. Here the made-up directory stands for the copied suite's.
        listed = {"alpha_one": "needs a program that is not built"}
        with mock.patch.object(run_tests, "COPIED_TESTS", self.tests), \
                mock.patch.object(run_tests, "COPIED_SKIP", listed):
            self.record("test_gamma.cpp")
            self.assertEqual(self.inventory.read_text(encoding="utf-8").splitlines(),
                             ["test_alpha.cpp\t2\t1", "test_beta.cpp\t2\t0", "test_gamma.cpp\t0\t4"])
            program = FakeProgram()
            status, text = self.main(program, "--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp")
            self.assertEqual(status, 0, text)
            self.assertEqual(program.asked(), {"alpha_two", "alpha_three", "beta_one", "beta_two"})
            self.assertIn("skipped alpha_one: needs a program that is not built", text)
            self.assertEqual(listed, {"alpha_one": "needs a program that is not built"})


# The stand-in test program, as a real process. Its first argument is a JSON file:
#   listed     the tests, in order, that --list prints and a run selects from;
#   failing    tests reported "[FAIL]", each with a line on standard error first;
#   says       {test: [line, ...]}: lines a case prints before its result;
#   hang_after after this many results the program stops printing and never ends;
#   exit       its exit status, whatever it reported.
# Like the copied runner (engine/tests/test_main.cpp) it flushes after each result.
STAND_IN = r'''
import json, sys, time
config = json.loads(open(sys.argv[1], encoding="utf-8").read())
args = sys.argv[2:]
if "--list" in args:
    print("\n".join(config["listed"]))
    sys.exit(0)
fragments = [a for a in args if not a.startswith("--")]
ran = [n for n in config["listed"] if not fragments or any(f in n for f in fragments)]
failed = 0
for i, n in enumerate(ran):
    if i == config.get("hang_after"):
        while True:
            time.sleep(1)
    for line in config.get("says", {}).get(n, []):
        print(line)
    if n in config.get("failing", []):
        sys.stderr.write(n + ".cpp:1: planted failure\n")
        sys.stderr.flush()
        print("[FAIL] " + n + " (1 failure)")
        failed += 1
    else:
        print("[ ok ] " + n)
    sys.stdout.flush()
print("t5d-tests: %d passed, %d failed, %d run" % (len(ran) - failed, failed, len(ran)))
sys.exit(config.get("exit", 1 if failed else 0))
'''

# Generous: only a hang reaches it.
BOUND = 30.0


class Pipe:
    """Stands for the tool's standard output when it is a pipe (CI): what is written reaches
    the reader only when flushed."""

    encoding = "utf-8"

    def __init__(self):
        self.changed = threading.Condition()
        self.pending: list[str] = []
        self.seen: list[str] = []

    def write(self, s: str) -> int:
        with self.changed:
            self.pending.append(s)
        return len(s)

    def flush(self) -> None:
        with self.changed:
            self.seen.extend(self.pending)
            self.pending.clear()
            self.changed.notify_all()

    def visible(self) -> str:
        with self.changed:
            return "".join(self.seen)

    def text(self) -> str:
        """Everything written, flushed or not (for a run that has ended)."""
        with self.changed:
            return "".join(self.seen + self.pending)

    def wait_for(self, pieces: list[str], timeout: float) -> bool:
        with self.changed:
            return self.changed.wait_for(lambda: all(p in "".join(self.seen) for p in pieces), timeout)


def echoed(text: str) -> list[str]:
    """The program's lines, as the tool passed them through."""
    return [ln[len(run_tests.ECHO):] for ln in text.splitlines() if ln.startswith(run_tests.ECHO)]


def own(text: str) -> list[str]:
    """The tool's own lines, with the seconds a run took taken out."""
    return [re.sub(r", \d+\.\d s\)", ", s)", ln) for ln in text.splitlines() if not ln.startswith(run_tests.ECHO)]


class PassedThrough(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        self.tests = self.dir / "tests"
        self.tests.mkdir()
        for name, tests in SUITES.items():
            (self.tests / name).write_text("".join(f"TEST({t}) {{}}\n" for t in tests), encoding="utf-8")
        self.exe = self.dir / "fake-tests"
        self.exe.write_text("", encoding="utf-8")
        self.script = self.dir / "stand_in.py"
        self.script.write_text(STAND_IN, encoding="utf-8")
        self.config = self.dir / "config.json"
        self.inventory = self.dir / "inventory.tsv"
        self.processes: list[subprocess.Popen] = []

    @contextlib.contextmanager
    def stand_in(self, **config):
        """The tool's process launches start the stand-in, with this configuration."""
        self.config.write_text(json.dumps({"listed": EVERY, **config}), encoding="utf-8")
        real = subprocess.Popen

        def popen(command, *args, **kwargs):
            p = real([sys.executable, str(self.script), str(self.config), *command[1:]], *args, **kwargs)
            self.processes.append(p)
            return p

        with mock.patch.object(subprocess, "Popen", popen):
            yield

    def main(self, *args, out=None, err=None):
        """Runs the tool's main; returns (exit status, standard output, standard error)."""
        argv = ["run_tests.py", "--exe", str(self.exe), "--tests-dir", str(self.tests), *args]
        out = Pipe() if out is None else out
        err = io.StringIO() if err is None else err
        with mock.patch.object(sys, "argv", argv), contextlib.redirect_stdout(out), \
                contextlib.redirect_stderr(err):
            try:
                status = run_tests.main()
            except SystemExit as e:
                status = e.code
        return status, out.text(), err.getvalue()

    def test_a_program_that_never_ends_shows_its_two_results_before_it_is_stopped(self):
        # The program reports two cases, then hangs. The tool must have printed (and flushed)
        # both lines while the program still runs; were it to hold them until the program
        # ends, the bounded wait is spent and the test fails, and the program is stopped all
        # the same.
        out, result = Pipe(), {}
        two = [f"{run_tests.ECHO}[ ok ] alpha_one\n", f"{run_tests.ECHO}[ ok ] alpha_two\n"]
        with self.stand_in(hang_after=2):
            runner = threading.Thread(target=lambda: result.setdefault("main", self.main(out=out)), daemon=True)
            runner.start()
            try:
                shown = out.wait_for(two, BOUND)
                still_running = [p for p in self.processes if p.poll() is None]
                before_the_end = out.visible()
            finally:
                for p in self.processes:
                    if p.poll() is None:
                        p.kill()
                runner.join(BOUND)
        self.assertTrue(shown, f"the two results were not shown while the program ran: {out.visible()!r}")
        self.assertEqual(len(still_running), 1, "the program had ended before its lines were seen")
        self.assertNotIn("suite (source file)", before_the_end)
        self.assertFalse(runner.is_alive(), "the tool did not end once the program was stopped")
        status, text, _ = result["main"]
        # Stopped: the cases it never reported fail the run, read from its output.
        self.assertEqual(status, 1, text)
        self.assertEqual(echoed(text), ["[ ok ] alpha_one", "[ ok ] alpha_two"])
        self.assertIn("FAILED  alpha_three (test_alpha.cpp): not reported", text)
        self.assertRegex(text, r"(?m)^total\s+2\s+7\s+0\s+\(9 selected")

    def test_every_line_is_passed_through_in_order_before_the_table(self):
        says = {"alpha_two": ["  alpha_two: 3 of 7 positions (a sanitiser build)", "total 99 0 0",
                              "inventory: 1 suites as recorded (x.tsv)"],
                "gamma_four": ["", "  the last case's line"]}
        with self.stand_in(says=says):
            status, text, err = self.main()
        self.assertEqual(status, 0, text)
        want = ["[ ok ] alpha_one", *says["alpha_two"], "[ ok ] alpha_two",
                *[f"[ ok ] {n}" for n in EVERY[2:-1]], *says["gamma_four"], "[ ok ] gamma_four",
                "t5d-tests: 9 passed, 0 failed, 9 run"]
        self.assertEqual(echoed(text), want)
        lines = text.splitlines()
        header = lines.index(next(ln for ln in lines if ln.startswith("suite (source file)")))
        self.assertTrue(all(ln.startswith(run_tests.ECHO) for ln in lines[:header]), lines[:header])
        self.assertFalse(any(ln.startswith(run_tests.ECHO) for ln in lines[header:]), lines[header:])
        # A line a case prints is never read as the tool's own: one "total" line, the tool's.
        totals = re.findall(r"(?m)^total +\d+.*$", text)
        self.assertEqual(len(totals), 1, totals)
        self.assertRegex(totals[0], r"^total\s+9\s+0\s+0\s+\(9 selected, \d+\.\d s\)$")
        self.assertEqual(own(text)[-1], re.sub(r", \d+\.\d s\)", ", s)", totals[0]))
        self.assertEqual(err, "")

    def test_a_failed_cases_standard_error_is_still_shown_and_not_passed_through(self):
        with self.stand_in(failing=["beta_two"]):
            status, text, err = self.main()
        self.assertEqual(status, 1, text)
        self.assertIn("FAILED  beta_two (test_beta.cpp): fail", text)
        self.assertIn("beta_two.cpp:1: planted failure", err)
        self.assertNotIn("planted failure", text)
        self.assertIn("[FAIL] beta_two (1 failure)", echoed(text))

    def test_standard_error_is_not_shown_when_every_test_passed(self):
        with self.stand_in(exit=0):
            status, text, err = self.main()
        self.assertEqual(status, 0, text)
        self.assertEqual(err, "")

    def test_the_results_are_read_from_the_output_never_from_the_exit_status(self):
        # Every case reported passed, and the program exits 3: the run passed.
        with self.stand_in(exit=3):
            status, text, _ = self.main()
        self.assertEqual(status, 0, text)
        # A case reported failed, and the program exits 0: the run failed.
        with self.stand_in(failing=["gamma_one"], exit=0):
            status, text, _ = self.main()
        self.assertEqual(status, 1, text)
        self.assertIn("FAILED  gamma_one (test_gamma.cpp): fail", text)

    def test_a_run_of_several_batches_prints_each_batchs_lines_batch_after_batch(self):
        with self.stand_in():
            status, text, _ = self.main("--inventory", str(self.inventory), "--write-inventory",
                                        "--skip-suite", "test_gamma.cpp")
            self.assertEqual(status, 0, text)
            real = run_tests.batches
            with mock.patch.object(run_tests, "batches", lambda names, every: real(names, every, limit=24)):
                status, text, _ = self.main("--inventory", str(self.inventory), "--skip-suite", "test_gamma.cpp")
        self.assertEqual(status, 0, text)
        self.assertEqual(echoed(text), [
            "[ ok ] alpha_one", "[ ok ] alpha_two", "t5d-tests: 2 passed, 0 failed, 2 run",
            "[ ok ] alpha_three", "[ ok ] beta_one", "t5d-tests: 2 passed, 0 failed, 2 run",
            "[ ok ] beta_two", "t5d-tests: 1 passed, 0 failed, 1 run"])
        self.assertIn("inventory: 3 suites as recorded", text)

    def test_the_table_json_inventory_and_status_are_those_of_a_captured_run(self):
        # The same runs, once through the stand-in process (passed through) and once through
        # FakeProgram (captured, as every run was before): the tool's own lines, its JSON and
        # its exit status agree, the seconds aside.
        def through_both(failing, *args):
            got = []
            for passed in (True, False):
                js = self.dir / f"run-{passed}.json"
                full = [*args, "--json", str(js)]
                if passed:
                    with self.stand_in(failing=list(failing)):
                        status, text, err = self.main(*full)
                else:
                    with mock.patch.object(run_tests, "run", FakeProgram(failing=failing)):
                        status, text, err = self.main(*full)
                    self.assertEqual(echoed(text), [])
                data = json.loads(js.read_text(encoding="utf-8"))
                data.pop("seconds")
                got.append((status, own(text), data))
            self.assertEqual(got[0], got[1])
            return got[0]

        inv = ["--inventory", str(self.inventory)]
        self.assertEqual(through_both((), *inv, "--write-inventory")[0], 0)
        self.assertEqual(through_both((), *inv)[0], 0)
        self.assertEqual(through_both(("beta_two",), *inv)[0], 1)
        self.assertEqual(through_both((), *inv, "--write-inventory", "--skip-suite", "test_gamma.cpp")[0], 0)
        self.assertEqual(through_both((), *inv, "--skip-suite", "test_gamma.cpp")[0], 0)
        self.assertEqual(through_both(("alpha_one",), *inv, "--skip-suite", "test_gamma.cpp")[0], 1)
        # An inventory that disagrees.
        self.inventory.write_text("test_alpha.cpp\t3\t0\n", encoding="utf-8")
        self.assertEqual(through_both((), *inv)[0], 1)


if __name__ == "__main__":
    unittest.main()

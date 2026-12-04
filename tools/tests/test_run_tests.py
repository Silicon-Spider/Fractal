"""Tests of tools/run_tests.py's --skip-suite: a suite left out of a run, and the inventory that
must say so.

The test program is stood in for: `run` is replaced by a function that answers --list and
reports "[ ok ]" for every test it is asked to run, and records what it was asked. The suites
are made-up source files in a temporary directory. Run: python -m unittest discover -s tools/tests
(the copy check's CI job runs it so), or python -m unittest tools/tests/test_run_tests.py.
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import subprocess
import sys
import tempfile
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


if __name__ == "__main__":
    unittest.main()

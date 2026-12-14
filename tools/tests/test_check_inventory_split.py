"""Tests of tools/check_inventory_split.py: two halves' inventories held to the whole's, every
suite in exactly one half or named as left out of both. Run: python -m unittest discover -s
tools/tests.
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parent.parent / "check_inventory_split.py"
spec = importlib.util.spec_from_file_location("check_inventory_split", TOOL)
split = importlib.util.module_from_spec(spec)
sys.modules["check_inventory_split"] = split
spec.loader.exec_module(split)

WHOLE = {"a.cpp": (3, 0), "b.cpp": (5, 0), "c.cpp": (2, 1), "d.cpp": (7, 0)}
FIRST = {"a.cpp": (3, 0), "b.cpp": (0, 5), "c.cpp": (2, 1), "d.cpp": (0, 7)}
SECOND = {"a.cpp": (0, 3), "b.cpp": (5, 0), "c.cpp": (0, 3), "d.cpp": (0, 7)}


def text_of(inventory: dict[str, tuple[int, int]]) -> str:
    return "".join(f"{suite}\t{passed}\t{skipped}\n" for suite, (passed, skipped) in inventory.items())


class Check(unittest.TestCase):
    def test_a_sound_split(self):
        problems, where = split.check(WHOLE, FIRST, SECOND, ["d.cpp"])
        self.assertEqual(problems, [])
        self.assertEqual(where, {"first": ["a.cpp", "c.cpp"], "second": ["b.cpp"], "neither": ["d.cpp"]})

    def test_a_suite_left_out_of_both_and_not_named_is_a_problem(self):
        problems, where = split.check(WHOLE, FIRST, SECOND, [])
        self.assertEqual(len(problems), 1)
        self.assertIn("d.cpp is left out of both halves", problems[0])
        self.assertEqual(where["neither"], [])

    def test_a_suite_named_as_left_out_that_a_half_runs_is_a_problem(self):
        problems, _ = split.check(WHOLE, FIRST, SECOND, ["d.cpp", "a.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("--neither names a.cpp", problems[0])

    def test_a_suite_that_both_halves_run_is_a_problem(self):
        second = dict(SECOND, **{"a.cpp": (3, 0)})
        problems, where = split.check(WHOLE, FIRST, second, ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("a.cpp runs in both halves", problems[0])
        self.assertNotIn("a.cpp", where["first"] + where["second"] + where["neither"])

    def test_a_suite_run_in_part_is_a_problem(self):
        # Two tests of five in one half and three in the other: the counts sum, and it is refused.
        first = dict(FIRST, **{"b.cpp": (2, 3)})
        second = dict(SECOND, **{"b.cpp": (3, 2)})
        problems, _ = split.check(WHOLE, first, second, ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("b.cpp: the whole inventory records 5 passed, 0 skipped", problems[0])

    def test_a_count_that_is_not_the_wholes_is_a_problem(self):
        first = dict(FIRST, **{"a.cpp": (2, 0)})
        problems, _ = split.check(WHOLE, first, SECOND, ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("a.cpp: the whole inventory records 3 passed", problems[0])

    def test_the_wholes_own_skips_stay_skips_in_the_half_that_runs_it(self):
        # c.cpp is 2 passed, 1 skipped in the whole: the half that runs it records the same, the
        # other 0 and 3. A half that records 3 and 0 runs a test the whole run skips.
        first = dict(FIRST, **{"c.cpp": (3, 0)})
        problems, _ = split.check(WHOLE, first, SECOND, ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("c.cpp", problems[0])

    def test_a_half_without_a_suite_or_with_one_more_is_a_problem(self):
        first = {k: v for k, v in FIRST.items() if k != "b.cpp"}
        second = dict(SECOND, **{"e.cpp": (1, 0)})
        problems, _ = split.check(WHOLE, first, second, ["d.cpp"], ("one.tsv", "two.tsv"))
        self.assertIn("one.tsv has no line for b.cpp", problems)
        self.assertIn("two.tsv records e.cpp, which the whole inventory does not hold", problems)
        self.assertEqual(len(problems), 2)

    def test_a_name_the_whole_does_not_hold_is_a_problem(self):
        problems, _ = split.check(WHOLE, FIRST, SECOND, ["d.cpp", "z.cpp"])
        self.assertEqual(problems, ["--neither names z.cpp, which the whole inventory does not hold"])

    def test_every_case_is_counted_once(self):
        _, where = split.check(WHOLE, FIRST, SECOND, ["d.cpp"])
        held = sum(WHOLE[s][0] for key in where for s in where[key])
        self.assertEqual(held, sum(passed for passed, _ in WHOLE.values()))


class Read(unittest.TestCase):
    def read(self, text: str):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "inventory.tsv"
            path.write_text(text, encoding="utf-8")
            return split.read_inventory(path)

    def test_reads_what_run_tests_writes(self):
        self.assertEqual(self.read(text_of(WHOLE)), WHOLE)

    def test_refuses_what_is_not_an_inventory(self):
        for text in ("", "a.cpp\t3\n", "a.cpp\t3\tx\n", "a.cpp\t-1\t0\n", "a.cpp\t3\t0\na.cpp\t3\t0\n", "a.cpp 3 0\n"):
            with self.subTest(text=text):
                with self.assertRaises(split.BadInventory):
                    self.read(text)

    def test_a_missing_file_is_refused(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(split.BadInventory):
                split.read_inventory(Path(d) / "absent.tsv")


class Main(unittest.TestCase):
    def run_main(self, whole, first, second, extra=()):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, inventory in (("whole.tsv", whole), ("first.tsv", first), ("second.tsv", second)):
                p = Path(d) / name
                if inventory is not None:
                    p.write_text(text_of(inventory), encoding="utf-8")
                paths.append(str(p))
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                status = split.main(["--whole", paths[0], "--half", paths[1], "--half", paths[2], *extra])
            return status, out.getvalue(), err.getvalue()

    def test_exit_0_and_what_it_prints(self):
        status, out, err = self.run_main(WHOLE, FIRST, SECOND, ["--neither", "d.cpp"])
        self.assertEqual(status, 0)
        self.assertEqual(err, "")
        lines = out.splitlines()
        self.assertEqual(lines[0], "first.tsv: 2 suites, 5 cases: a.cpp c.cpp")
        self.assertEqual(lines[1], "second.tsv: 1 suites, 5 cases: b.cpp")
        self.assertEqual(lines[2], "left out of both: 1 suites, 7 cases: d.cpp")
        self.assertEqual(
            lines[3],
            "check_inventory_split: 4 suites and 17 cases of whole.tsv, "
            "each in exactly one half or named as left out (17 cases held)",
        )

    def test_exit_1_on_a_problem(self):
        status, out, _ = self.run_main(WHOLE, FIRST, SECOND)
        self.assertEqual(status, 1)
        self.assertIn("PROBLEM d.cpp is left out of both halves and is not named with --neither", out)
        self.assertIn("check_inventory_split: 1 problem(s)", out)

    def test_exit_2_on_a_file_that_cannot_be_read(self):
        status, out, err = self.run_main(WHOLE, FIRST, None, ["--neither", "d.cpp"])
        self.assertEqual(status, 2)
        self.assertEqual(out, "")
        self.assertIn("second.tsv", err)

    def test_exit_2_on_wrong_options(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "w.tsv"
            p.write_text(text_of(WHOLE), encoding="utf-8")
            err = io.StringIO()
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(err):
                one_half = split.main(["--whole", str(p), "--half", str(p)])
                three = split.main(["--whole", str(p), "--half", str(p), "--half", str(p), "--half", str(p)])
                twice = split.main(
                    ["--whole", str(p), "--half", str(p), "--half", str(p), "--neither", "a.cpp", "--neither", "a.cpp"]
                )
                no_whole = split.main(["--half", str(p), "--half", str(p)])
            self.assertEqual((one_half, three, twice, no_whole), (2, 2, 2, 2))

    def test_the_repositorys_own_two_thread_inventories_divide_the_whole(self):
        # The thread-sanitiser jobs' two inventories against the whole suite's. CI's own step
        # names the suites both leave out; here they are read from the files, and what must
        # hold whatever they are: every other suite runs whole in exactly one half, and no suite
        # that starts a thread is left out of both (NM17), the Lazy SMP suite above all.
        root = TOOL.parent / "inventory"
        whole = split.read_inventory(root / "fractal-tests.tsv")
        threads = split.read_inventory(root / "fractal-tests-thread-threads.tsv")
        rest = split.read_inventory(root / "fractal-tests-thread-rest.tsv")
        nothing = {suite: (0, passed + skipped) for suite, (passed, skipped) in whole.items()}
        left_out = sorted(s for s in whole if threads.get(s) == nothing[s] and rest.get(s) == nothing[s])
        problems, where = split.check(whole, threads, rest, left_out)
        self.assertEqual(problems, [])
        self.assertEqual(sorted(where["first"] + where["second"] + where["neither"]), sorted(whole))
        start_threads = {
            "test_engine.cpp",
            "test_inline_vector.cpp",
            "test_legality.cpp",
            "test_pool.cpp",
            "test_protocol.cpp",
            "test_selfplay.cpp",
            "test_threads.cpp",
        }
        self.assertEqual(start_threads - set(whole), set())
        self.assertEqual(start_threads & set(where["neither"]), set())
        self.assertEqual(start_threads - set(where["first"]), set())

    def test_the_repositorys_own_two_scalar_path_inventories_divide_the_whole(self):
        # The scalar-path address and undefined-behaviour jobs' two inventories against the
        # whole suite's. Nothing is left out of that pass (the widest-path job runs the whole
        # suite, and these two run it again between them): every suite runs whole in exactly
        # one of the two, none is left out of both, and neither job is empty.
        root = TOOL.parent / "inventory"
        whole = split.read_inventory(root / "fractal-tests.tsv")
        first = split.read_inventory(root / "fractal-tests-scalar-first.tsv")
        second = split.read_inventory(root / "fractal-tests-scalar-second.tsv")
        problems, where = split.check(whole, first, second, [])
        self.assertEqual(problems, [])
        self.assertEqual(where["neither"], [])
        self.assertEqual(sorted(where["first"] + where["second"]), sorted(whole))
        self.assertNotEqual(where["first"], [])
        self.assertNotEqual(where["second"], [])
        passed = sum(p for p, _ in whole.values())
        self.assertEqual(sum(p for p, _ in first.values()) + sum(p for p, _ in second.values()), passed)


if __name__ == "__main__":
    unittest.main()

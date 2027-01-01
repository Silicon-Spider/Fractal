"""Tests of tools/check_inventory_split.py: the parts' inventories held to the whole's, every
suite in exactly one part or named as left out of all. Run: python -m unittest discover -s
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
# Three parts: the first of the two divided once more.
THIRD = {"a.cpp": (0, 3), "b.cpp": (0, 5), "c.cpp": (2, 1), "d.cpp": (0, 7)}
FIRST_OF_THREE = dict(FIRST, **{"c.cpp": (0, 3)})
THREE = [FIRST_OF_THREE, SECOND, THIRD]


def text_of(inventory: dict[str, tuple[int, int]]) -> str:
    return "".join(f"{suite}\t{passed}\t{skipped}\n" for suite, (passed, skipped) in inventory.items())


class Check(unittest.TestCase):
    def test_a_sound_split(self):
        problems, runs, left = split.check(WHOLE, [FIRST, SECOND], ["d.cpp"])
        self.assertEqual(problems, [])
        self.assertEqual((runs, left), ([["a.cpp", "c.cpp"], ["b.cpp"]], ["d.cpp"]))

    def test_a_sound_split_in_three(self):
        problems, runs, left = split.check(WHOLE, THREE, ["d.cpp"])
        self.assertEqual(problems, [])
        self.assertEqual((runs, left), ([["a.cpp"], ["b.cpp"], ["c.cpp"]], ["d.cpp"]))

    def test_a_suite_left_out_of_all_and_not_named_is_a_problem(self):
        for parts in ([FIRST, SECOND], THREE):
            problems, _, left = split.check(WHOLE, parts, [])
            self.assertEqual(problems, ["d.cpp is left out of every part and is not named with --neither"])
            self.assertEqual(left, [])

    def test_a_suite_lost_when_a_part_is_divided_is_a_problem(self):
        # The first part gives up c.cpp and the third does not take it.
        problems, _, _ = split.check(WHOLE, [FIRST_OF_THREE, SECOND, dict(THIRD, **{"c.cpp": (0, 3)})], ["d.cpp"])
        self.assertEqual(problems, ["c.cpp is left out of every part and is not named with --neither"])

    def test_a_suite_named_as_left_out_that_a_part_runs_is_a_problem(self):
        for parts in ([FIRST, SECOND], THREE):
            problems, _, _ = split.check(WHOLE, parts, ["d.cpp", "a.cpp"])
            self.assertEqual(problems, ["--neither names a.cpp, but part 1 runs it"])

    def test_a_suite_that_two_parts_run_is_a_problem(self):
        second = dict(SECOND, **{"a.cpp": (3, 0)})
        problems, runs, left = split.check(WHOLE, [FIRST, second], ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("a.cpp runs in more than one part, part 1 and part 2", problems[0])
        self.assertNotIn("a.cpp", [s for suites in (*runs, left) for s in suites])
        # Of three, any two: the first and the third here, the second leaving it out.
        problems, runs, left = split.check(WHOLE, [FIRST_OF_THREE, SECOND, dict(THIRD, **{"a.cpp": (3, 0)})], ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("a.cpp runs in more than one part, part 1 and part 3", problems[0])
        self.assertNotIn("a.cpp", [s for suites in (*runs, left) for s in suites])

    def test_a_suite_run_in_part_is_a_problem(self):
        # Two tests of five in one part and three in another: the counts sum, and it is refused, and so
        # is a part that runs some of a suite that another runs whole.
        first = dict(FIRST, **{"b.cpp": (2, 3)})
        second = dict(SECOND, **{"b.cpp": (3, 2)})
        problems, _, _ = split.check(WHOLE, [first, second], ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("b.cpp: the whole inventory records 5 passed, 0 skipped; part 1 2 and 3, part 2 3 and 2: neither", problems[0])
        problems, _, _ = split.check(WHOLE, [FIRST_OF_THREE, SECOND, dict(THIRD, **{"b.cpp": (1, 4)})], ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("b.cpp: the whole inventory records 5 passed, 0 skipped", problems[0])

    def test_a_count_that_is_not_the_wholes_is_a_problem(self):
        first = dict(FIRST, **{"a.cpp": (2, 0)})
        problems, _, _ = split.check(WHOLE, [first, SECOND], ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("a.cpp: the whole inventory records 3 passed", problems[0])

    def test_the_wholes_own_skips_stay_skips_in_the_part_that_runs_it(self):
        # c.cpp is 2 passed, 1 skipped in the whole: the part that runs it records the same, the
        # other 0 and 3. A part that records 3 and 0 runs a test the whole run skips.
        first = dict(FIRST, **{"c.cpp": (3, 0)})
        problems, _, _ = split.check(WHOLE, [first, SECOND], ["d.cpp"])
        self.assertEqual(len(problems), 1)
        self.assertIn("c.cpp", problems[0])

    def test_a_part_without_a_suite_or_with_one_more_is_a_problem(self):
        first = {k: v for k, v in FIRST.items() if k != "b.cpp"}
        second = dict(SECOND, **{"e.cpp": (1, 0)})
        problems, _, _ = split.check(WHOLE, [first, second], ["d.cpp"], ["one.tsv", "two.tsv"])
        self.assertIn("one.tsv has no line for b.cpp", problems)
        self.assertIn("two.tsv records e.cpp, which the whole inventory does not hold", problems)
        self.assertEqual(len(problems), 2)

    def test_a_name_the_whole_does_not_hold_is_a_problem(self):
        problems, _, _ = split.check(WHOLE, [FIRST, SECOND], ["d.cpp", "z.cpp"])
        self.assertEqual(problems, ["--neither names z.cpp, which the whole inventory does not hold"])

    def test_every_case_is_counted_once(self):
        for parts in ([FIRST, SECOND], THREE):
            _, runs, left = split.check(WHOLE, parts, ["d.cpp"])
            held = sum(WHOLE[s][0] for suites in (*runs, left) for s in suites)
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
    def run_main(self, whole, parts, extra=()):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, inventory in zip(("whole.tsv", "first.tsv", "second.tsv", "third.tsv"), (whole, *parts)):
                p = Path(d) / name
                if inventory is not None:
                    p.write_text(text_of(inventory), encoding="utf-8")
                paths.append(str(p))
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                status = split.main(["--whole", paths[0], *(a for p in paths[1:] for a in ("--part", p)), *extra])
            return status, out.getvalue(), err.getvalue()

    def test_exit_0_and_what_it_prints(self):
        status, out, err = self.run_main(WHOLE, [FIRST, SECOND], ["--neither", "d.cpp"])
        self.assertEqual(status, 0)
        self.assertEqual(err, "")
        lines = out.splitlines()
        self.assertEqual(lines[0], "first.tsv: 2 suites, 5 cases: a.cpp c.cpp")
        self.assertEqual(lines[1], "second.tsv: 1 suites, 5 cases: b.cpp")
        self.assertEqual(lines[2], "left out of every part: 1 suites, 7 cases: d.cpp")
        self.assertEqual(
            lines[3],
            "check_inventory_split: 4 suites and 17 cases of whole.tsv, "
            "each in exactly one part or named as left out (17 cases held)",
        )
        status, out, _ = self.run_main(WHOLE, THREE, ["--neither", "d.cpp"])
        self.assertEqual(status, 0)
        self.assertEqual(out.splitlines()[2], "third.tsv: 1 suites, 2 cases: c.cpp")
        self.assertIn("(17 cases held)", out)

    def test_exit_1_on_a_problem(self):
        status, out, _ = self.run_main(WHOLE, [FIRST, SECOND])
        self.assertEqual(status, 1)
        self.assertIn("PROBLEM d.cpp is left out of every part and is not named with --neither", out)
        self.assertIn("check_inventory_split: 1 problem(s)", out)

    def test_exit_2_on_a_file_that_cannot_be_read(self):
        status, out, err = self.run_main(WHOLE, [FIRST, None], ["--neither", "d.cpp"])
        self.assertEqual(status, 2)
        self.assertEqual(out, "")
        self.assertIn("second.tsv", err)

    def test_exit_2_on_wrong_options(self):
        with tempfile.TemporaryDirectory() as d:
            p, q = Path(d) / "w.tsv", Path(d) / "q.tsv"
            for path in (p, q):
                path.write_text(text_of(WHOLE), encoding="utf-8")
            err = io.StringIO()
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(err):
                one_part = split.main(["--whole", str(p), "--part", str(p)])
                same_file = split.main(["--whole", str(p), "--part", str(p), "--part", str(q), "--part", str(p)])
                twice = split.main(
                    ["--whole", str(p), "--part", str(p), "--part", str(q), "--neither", "a.cpp", "--neither", "a.cpp"]
                )
                no_whole = split.main(["--part", str(p), "--part", str(q)])
            self.assertEqual((one_part, same_file, twice, no_whole), (2, 2, 2, 2))

    def test_the_repositorys_own_two_thread_inventories_divide_the_whole(self):
        # The thread-sanitiser jobs' two inventories against the whole suite's. CI's own step
        # names the suites both leave out; here they are read from the files, and what must
        # hold whatever they are: every other suite runs whole in exactly one part, and no suite
        # that starts a thread is left out of both (NM17), the Lazy SMP suite above all.
        root = TOOL.parent / "inventory"
        whole = split.read_inventory(root / "fractal-tests.tsv")
        threads = split.read_inventory(root / "fractal-tests-thread-threads.tsv")
        rest = split.read_inventory(root / "fractal-tests-thread-rest.tsv")
        nothing = {suite: (0, passed + skipped) for suite, (passed, skipped) in whole.items()}
        left_out = sorted(s for s in whole if threads.get(s) == nothing[s] and rest.get(s) == nothing[s])
        problems, runs, left = split.check(whole, [threads, rest], left_out)
        self.assertEqual(problems, [])
        self.assertEqual(sorted(runs[0] + runs[1] + left), sorted(whole))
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
        self.assertEqual(start_threads & set(left), set())
        self.assertEqual(start_threads - set(runs[0]), set())

    def test_the_repositorys_own_three_scalar_path_inventories_divide_the_whole(self):
        # The scalar-path address and undefined-behaviour jobs' three inventories against the
        # whole suite's. Nothing is left out of that pass (the widest-path job runs the whole
        # suite, and these three run it again between them): every suite runs whole in exactly
        # one of the three, none is left out of all, and no job is empty.
        root = TOOL.parent / "inventory"
        whole = split.read_inventory(root / "fractal-tests.tsv")
        names = ["fractal-tests-scalar-first.tsv", "fractal-tests-scalar-second.tsv", "fractal-tests-scalar-third.tsv"]
        parts = [split.read_inventory(root / name) for name in names]
        problems, runs, left = split.check(whole, parts, [])
        self.assertEqual(problems, [])
        self.assertEqual(left, [])
        self.assertEqual(sorted(s for suites in runs for s in suites), sorted(whole))
        self.assertNotIn([], runs)
        self.assertEqual(sum(p for part in parts for p, _ in part.values()), sum(p for p, _ in whole.values()))


if __name__ == "__main__":
    unittest.main()

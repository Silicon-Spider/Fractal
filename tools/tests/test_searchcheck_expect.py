"""Tests of fractal-searchcheck's --expect (tools/bench/fractal_searchcheck.cpp): a checksum equal
to the run's passes, one that differs prints both numbers and exits 1, and a malformed value is
refused (exit 2). Also the depth bound: a --depth above the search's greatest depth is refused; and
--switches: the named switches of the heuristics set on, after --heuristics off and --driver plain,
every other switch left as they left it, and a list with an unknown, repeated or empty name refused
(exit 2).

New code, written for Fractal. It runs the BUILT tool, found at $FRACTAL_SEARCHCHECK or else
build/engine/fractal-searchcheck under the repository's root, on a record written here (two
turns of a standard game, from the rulebook's notation); where no built tool is found the tests
are skipped, and say so. Run: python -m unittest discover -s tools/tests, after a build.
"""
from __future__ import annotations

import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
NAME = "fractal-searchcheck.exe" if os.name == "nt" else "fractal-searchcheck"
TOOL = Path(os.environ.get("FRACTAL_SEARCHCHECK", ROOT / "build" / "engine" / NAME))

RECORD = '[Board "Standard"]\n[Mode "5D"]\n1.(0T1)e2e4 / (0T1)e7e5\n2.(0T2)Ng1f3 / (0T2)Nb8c6\n'
CHECKSUM = re.compile(r"^checksum over \(value, bound, proven, nodes\) of every position in order: (\d+)$", re.M)


@unittest.skipUnless(TOOL.is_file(), f"no built fractal-searchcheck at {TOOL}")
class Expect(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        Path(cls.dir.name, "a.5dpgn").write_text(RECORD)
        first = cls.run_tool()
        assert first.returncode == 0, first.stdout + first.stderr
        found = CHECKSUM.findall(first.stdout)
        assert len(found) == 1, first.stdout
        cls.checksum = int(found[0])

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @classmethod
    def run_tool(cls, *extra: str) -> subprocess.CompletedProcess:
        return subprocess.run([str(TOOL), "--records", cls.dir.name, "--depth", "1", "--nodes", "50", *extra],
                              capture_output=True, text=True, timeout=600)

    def test_the_runs_checksum_passes(self):
        r = self.run_tool("--expect", str(self.checksum))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn(f"checksum as expected: {self.checksum}", r.stdout)

    def test_another_checksum_prints_both_and_exits_1(self):
        other = (self.checksum + 1) % (1 << 64)
        r = self.run_tool("--expect", str(other))
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn(f"CHECKSUM DIFFERS: expected {other}, this run {self.checksum}", r.stdout)
        self.assertIn("findings: 0", r.stdout)

    def test_a_malformed_value_is_refused(self):
        for bad in ("12x", "-1", "", "18446744073709551616", "0x10"):
            with self.subTest(value=bad):
                r = self.run_tool("--expect", bad)
                self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
                self.assertIn("--expect wants a whole number", r.stderr)
                self.assertNotIn("checksum over", r.stdout)

    def test_a_depth_above_the_searchs_greatest_is_refused(self):
        # The default quiescence (2 turns): the greatest depth is 253.
        r = subprocess.run([str(TOOL), "--records", self.dir.name, "--depth", "254", "--nodes", "50"],
                           capture_output=True, text=True, timeout=600)
        self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
        self.assertIn("the search's greatest depth is 253", r.stderr)
        r = subprocess.run([str(TOOL), "--records", self.dir.name, "--depth", "255", "--nodes", "50", "--quiescence", "0"],
                           capture_output=True, text=True, timeout=600)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


    def heuristics_line(self, r: subprocess.CompletedProcess) -> str:
        lines = [line for line in r.stdout.splitlines() if line.startswith("heuristics ")]
        self.assertEqual(len(lines), 1, r.stdout)
        return lines[0]

    def test_switches_set_the_named_switches_on(self):
        r = self.run_tool("--heuristics", "off", "--switches", "history,killers")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("findings: 0", r.stdout)
        self.assertEqual(self.heuristics_line(r),
                         "heuristics off, on by --switches history,killers: history on, killers on, reverse futility off, null move off, "
                         "iir off, late-move caps off, lmr off, rank pruning off, branches last at the root off, below it off"
                         ", neutral landing off, neutral optional off, the root's mate check off")
        r = self.run_tool("--heuristics", "off", "--switches", "branches_last_root")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(self.heuristics_line(r),
                         "heuristics off, on by --switches branches_last_root: history off, killers off, reverse futility off, null move off, "
                         "iir off, late-move caps off, lmr off, rank pruning off, branches last at the root on, below it off"
                         ", neutral landing off, neutral optional off, the root's mate check off")
        r = self.run_tool("--heuristics", "off", "--switches", "branches_last_below")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertTrue(self.heuristics_line(r).endswith("rank pruning off, branches last at the root off, below it on, neutral landing off, neutral optional off, the root's mate check off"), self.heuristics_line(r))
        r = self.run_tool("--driver", "plain", "--switches", "lmr")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(self.heuristics_line(r),
                         "heuristics the search's own, on by --switches lmr: history off, killers off, reverse futility off, null move off, "
                         "iir off, late-move caps off, lmr on, rank pruning off, branches last at the root off, below it off"
                         ", neutral landing off, neutral optional off, the root's mate check off")
        for name, line in (("neutral_landing", "neutral landing on, neutral optional off, the root's mate check off"), ("neutral_optional", "neutral landing off, neutral optional on, the root's mate check off")):
            r = self.run_tool("--heuristics", "off", "--switches", name)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertTrue(self.heuristics_line(r).endswith("branches last at the root off, below it off, " + line), self.heuristics_line(r))
        # Without the flag the line names none.
        self.assertEqual(self.heuristics_line(self.run_tool("--heuristics", "off")),
                         "heuristics off: history off, killers off, reverse futility off, null move off, iir off, late-move caps off, "
                         "lmr off, rank pruning off, branches last at the root off, below it off"
                         ", neutral landing off, neutral optional off, the root's mate check off")

    def test_switches_with_a_name_that_is_no_switch_refused(self):
        for bad, why in (("histroy", "no switch of the heuristics is called histroy"), ("history,history", "history named twice"),
                         ("", "an empty name"), ("history,", "an empty name"), (",killers", "an empty name"),
                         ("History", "no switch of the heuristics is called History")):
            with self.subTest(value=bad):
                r = self.run_tool("--switches", bad)
                self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
                self.assertIn(why, r.stderr)
                self.assertNotIn("checksum over", r.stdout)


if __name__ == "__main__":
    unittest.main()

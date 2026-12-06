"""Tests of fractal-searchcheck's --expect (tools/bench/fractal_searchcheck.cpp): a checksum equal
to the run's passes, one that differs prints both numbers and exits 1, and a malformed value is
refused (exit 2). Also the depth bound: a --depth above the search's greatest depth is refused.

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


if __name__ == "__main__":
    unittest.main()

"""Tests of tools/check_selfplay.py: the pin read and written, the settings and the slice's checksum
read from a run's lines, and the check and the recording against a stand-in for the tool.

The stand-in is a small Python program written here, run as `python stand_in.py --slice ...`; how
it answers is set by the environment variable STAND_IN (see STAND_IN below). Run: python -m
unittest discover -s tools/tests.
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TOOL = Path(__file__).resolve().parent.parent / "check_selfplay.py"
spec = importlib.util.spec_from_file_location("check_selfplay", TOOL)
check_selfplay = importlib.util.module_from_spec(spec)
sys.modules["check_selfplay"] = check_selfplay
spec.loader.exec_module(check_selfplay)

# A stand-in for `fractal-selfplay --slice`, its slice checksum 42. STAND_IN: "honest" answers as
# the tool does; "silent" prints nothing; "two" prints two slice lines; "undecided" prints its
# lines and exits 1 (a game of the slice undecided); "crash" exits 2; "seed" prints another seed;
# "noslice" prints a header and no slice line; "noargs" exits 2 unless given --slice,
# --no-recheck and --records.
STAND_IN = """\
import os, sys
mode = os.environ.get("STAND_IN", "honest")
args = sys.argv[1:]
if mode == "noargs" and not ("--slice" in args and "--no-recheck" in args and "--records" in args):
    sys.exit(2)
if mode == "crash":
    print("fractal-selfplay: error", file=sys.stderr)
    sys.exit(2)
if mode != "silent":
    print("fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp)")
    print("commit           abc")
    print("machine          a laptop (not in any checksum)")
    print("net              bootstrap (spec 8.1)")
    print("seed             " + ("7" if mode == "seed" else "20261205"))
    print("cap              200 turns or 400 boards")
    print("nodes            300 a turn")
    print("openings         k in 1..8")
    print("retries          4")
    print("budgets          generator 100000")
    print("engine           Threads 1, Hash 64 MiB")
    print("verdicts         cross-checked")
    print("game   0 | set-up Standard | ... | cap boards")
    print("data game=0 record=game 0 nodes 300")
    print("checksum 99 over 40 games (0 to 975)")
    if mode != "noslice":
        print("slice checksum 42 over 40 games (every 25th)")
    if mode == "two":
        print("slice checksum 43 over 40 games (every 25th)")
if mode == "undecided":
    sys.exit(1)
sys.exit(0)
"""

SETTINGS = {
    "net": "bootstrap (spec 8.1)",
    "seed": "20261205",
    "cap": "200 turns or 400 boards",
    "nodes": "300 a turn",
    "openings": "k in 1..8",
    "retries": "4",
    "budgets": "generator 100000",
    "engine": "Threads 1, Hash 64 MiB",
    "verdicts": "cross-checked",
}


class Base(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)
        self.stand_in = self.root / "stand_in.py"
        self.stand_in.write_text(STAND_IN, encoding="utf-8")
        self.command = [sys.executable, str(self.stand_in)]
        self.pin = self.root / "selfplay-slice.txt"

    def tearDown(self):
        self.dir.cleanup()

    def mode(self, name):
        return mock.patch.dict(os.environ, {"STAND_IN": name})


class PinTests(Base):
    def test_written_pin_reads_back_with_its_header(self):
        check_selfplay.write_pin(self.pin, 1234567890123456789, SETTINGS)
        self.assertEqual(check_selfplay.read_pin(self.pin), (1234567890123456789, SETTINGS))
        self.assertTrue(self.pin.read_text(encoding="utf-8").startswith("# The checksum of NM16's self-play slice"))

    def test_pin_with_two_slice_lines_is_an_error(self):
        check_selfplay.write_pin(self.pin, 1, SETTINGS)
        self.pin.write_text(self.pin.read_text(encoding="utf-8") + "slice 2\n", encoding="utf-8")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.pin)

    def test_pin_missing_a_setting_is_an_error(self):
        check_selfplay.write_pin(self.pin, 1, SETTINGS)
        text = "".join(l for l in self.pin.read_text(encoding="utf-8").splitlines(True) if not l.startswith("setting seed"))
        self.pin.write_text(text, encoding="utf-8")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.pin)

    def test_pin_with_a_stray_line_is_an_error(self):
        check_selfplay.write_pin(self.pin, 1, SETTINGS)
        self.pin.write_text(self.pin.read_text(encoding="utf-8") + "waive everything\n", encoding="utf-8")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.pin)

    def test_pin_giving_a_setting_twice_is_an_error(self):
        # Twice with the same text and twice with another: neither is a pin (the first would hide
        # nothing, the second would let a reader take either value).
        for value in (SETTINGS["seed"], "7"):
            check_selfplay.write_pin(self.pin, 1, SETTINGS)
            self.pin.write_text(self.pin.read_text(encoding="utf-8") + f"setting seed {value}\n", encoding="utf-8")
            with self.assertRaisesRegex(check_selfplay.SelfplayError, "seed is given twice"):
                check_selfplay.read_pin(self.pin)

    def test_absent_pin_is_an_error(self):
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.root / "absent.txt")


class ReadTests(unittest.TestCase):
    def test_checksum_wants_exactly_one_line(self):
        self.assertEqual(check_selfplay.checksum_of("slice checksum 7 over 40 games (every 25th)\n"), 7)
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.checksum_of("checksum 7 over 40 games\n")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.checksum_of("slice checksum 7 over 40 games\nslice checksum 8 over 40 games\n")

    def test_a_partial_slice_is_not_read(self):
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.checksum_of("slice checksum not printed: 39 of the slice's 40 games were played\n")

    def test_settings_come_from_the_header(self):
        text = "".join(f"{k}   {v}\n" for k, v in SETTINGS.items()) + "machine  x\ncommit y\n"
        self.assertEqual(check_selfplay.settings_of(text), SETTINGS)
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.settings_of("seed 1\n")

    def test_settings_take_the_first_line_of_a_key(self):
        # The header comes first: a later line that starts with a setting's key is not the setting.
        text = "".join(f"{k}   {v}\n" for k, v in SETTINGS.items()) + "seed   7\nnodes 1\n"
        self.assertEqual(check_selfplay.settings_of(text), SETTINGS)


class CheckTests(Base):
    def recorded(self):
        check_selfplay.write_pin(self.pin, 42, SETTINGS)

    def test_honest_matching_pin_passes(self):
        self.recorded()
        with self.mode("honest"):
            status, message = check_selfplay.check(self.command, "records", self.pin)
        self.assertEqual(status, 0, message)

    def test_the_slice_arguments_are_passed(self):
        self.recorded()
        with self.mode("noargs"):
            status, _ = check_selfplay.check(self.command, "records", self.pin)
        self.assertEqual(status, 0)

    def test_other_checksum_fails(self):
        check_selfplay.write_pin(self.pin, 41, SETTINGS)
        with self.mode("honest"):
            status, message = check_selfplay.check(self.command, "records", self.pin)
        self.assertEqual(status, 1)
        self.assertIn("the slice checksum is 42, the pin 41", message)

    def test_other_setting_fails(self):
        self.recorded()
        with self.mode("seed"):
            status, message = check_selfplay.check(self.command, "records", self.pin)
        self.assertEqual(status, 1)
        self.assertIn("setting seed", message)

    def test_undecided_slice_fails_even_with_the_pinned_checksum(self):
        self.recorded()
        with self.mode("undecided"):
            status, message = check_selfplay.check(self.command, "records", self.pin)
        self.assertEqual(status, 1)
        self.assertIn("undecided or had a fault", message)

    def test_errors_of_the_run(self):
        self.recorded()
        for mode in ("silent", "two", "crash", "noslice"):
            with self.subTest(mode=mode), self.mode(mode):
                with self.assertRaises(check_selfplay.SelfplayError):
                    check_selfplay.check(self.command, "records", self.pin)


class RecordTests(Base):
    def test_record_writes_the_pin(self):
        with self.mode("honest"):
            status, message = check_selfplay.record(self.command, "records", self.pin)
        self.assertEqual(status, 0, message)
        self.assertEqual(check_selfplay.read_pin(self.pin), (42, SETTINGS))

    def test_undecided_slice_is_not_recorded(self):
        with self.mode("undecided"):
            status, message = check_selfplay.record(self.command, "records", self.pin)
        self.assertEqual(status, 1)
        self.assertFalse(self.pin.exists())
        self.assertIn("not recorded", message)

    def test_main_exit_statuses(self):
        check_selfplay.write_pin(self.pin, 42, SETTINGS)
        out = io.StringIO()
        with self.mode("honest"), contextlib.redirect_stdout(out):
            self.assertEqual(check_selfplay.main(["--exe", sys.executable, "--records", "r", "--pin", str(self.pin)]), 2)
        with self.mode("crash"), contextlib.redirect_stdout(out):
            self.assertEqual(check_selfplay.main(["--exe", str(self.stand_in), "--records", "r", "--pin", str(self.root / "no")]), 2)


if __name__ == "__main__":
    unittest.main()

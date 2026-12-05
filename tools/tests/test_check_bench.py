"""Tests of tools/check_bench.py: the pin read and written, the signature read from the bench's
lines, and the check and the recording against a stand-in for the engine.

The stand-in is a small Python program written here, run as `python stand_in.py bench ...`; how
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

TOOL = Path(__file__).resolve().parent.parent / "check_bench.py"
spec = importlib.util.spec_from_file_location("check_bench", TOOL)
check_bench = importlib.util.module_from_spec(spec)
sys.modules["check_bench"] = check_bench
spec.loader.exec_module(check_bench)

# A stand-in for `fractal bench`, its signature 42. STAND_IN: "honest" answers as the engine does;
# "ignores" prints its lines but no `expect` line and exits 0 (a bench that ignored --expect);
# "silent" prints nothing; "two" prints two signature lines; "fails" prints its lines and exits 3;
# "liar" says any --expect is ok, whatever it printed; "okfails" answers as "honest" does and then
# exits 1 all the same (a bench whose exit status says it failed).
STAND_IN = """\
import os, sys
mode = os.environ.get("STAND_IN", "honest")
args = sys.argv[1:]
if mode != "silent":
    print("bench position 1 nodes 5 depth 1 score cp 0 name Standard")
    print("bench nodes 5")
    print("bench signature 42")
if mode == "two":
    print("bench signature 43")
if mode == "fails":
    sys.exit(3)
if mode == "okfails":
    print("bench expect " + args[args.index("--expect") + 1] + " ok")
    sys.exit(1)
if mode == "liar" and "--expect" in args:
    print("bench expect " + args[args.index("--expect") + 1] + " ok")
if mode == "honest" and "--expect" in args:
    want = args[args.index("--expect") + 1]
    if want == "42":
        print("bench expect 42 ok")
    else:
        print("bench expect " + want + " differs from the signature 42")
        sys.exit(1)
sys.exit(0)
"""


class Base(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)
        self.stand_in = self.root / "stand_in.py"
        self.stand_in.write_text(STAND_IN, encoding="utf-8")
        self.command = [sys.executable, str(self.stand_in)]
        self.pin = self.root / "bench-signature.txt"

    def tearDown(self):
        self.dir.cleanup()

    def mode(self, name):
        return mock.patch.dict(os.environ, {"STAND_IN": name})


class PinTests(Base):
    def test_written_pin_reads_back_with_its_header(self):
        check_bench.write_pin(self.pin, 1234567890123456789)
        self.assertEqual(check_bench.read_pin(self.pin), 1234567890123456789)
        text = self.pin.read_text(encoding="utf-8")
        self.assertTrue(text.startswith("# The signature of `fractal bench`"))
        self.assertIn("--record", text)

    def test_comments_and_blank_lines_are_ignored(self):
        self.pin.write_text("# a note\n\n  signature 7  \n# another\n", encoding="utf-8")
        self.assertEqual(check_bench.read_pin(self.pin), 7)

    def test_a_bad_pin_is_an_error(self):
        for text in ["", "# only a comment\n", "signature 1\nsignature 2\n", "signature x\n", "sig 5\n",
                     "signature -5\n", "signature 42 and more\n", "signature 42x\n"]:
            with self.subTest(text=text):
                self.pin.write_text(text, encoding="utf-8")
                with self.assertRaises(check_bench.BenchError):
                    check_bench.read_pin(self.pin)

    def test_a_missing_pin_is_an_error(self):
        with self.assertRaises(check_bench.BenchError):
            check_bench.read_pin(self.root / "none.txt")


class SignatureTests(unittest.TestCase):
    def test_one_signature_line(self):
        self.assertEqual(check_bench.signature_of("bench nodes 9\nbench signature 99\n"), 99)

    def test_none_or_two_is_an_error(self):
        for text in ["bench nodes 9\n", "bench signature 1\nbench signature 1\n", "info string bench signature 3\n"]:
            with self.subTest(text=text):
                with self.assertRaises(check_bench.BenchError):
                    check_bench.signature_of(text)


class CheckTests(Base):
    def test_the_pinned_signature_passes(self):
        check_bench.write_pin(self.pin, 42)
        with self.mode("honest"):
            status, message = check_bench.check(self.command, self.pin)
        self.assertEqual(status, 0)
        self.assertIn("42", message)

    def test_another_signature_fails_naming_both(self):
        check_bench.write_pin(self.pin, 41)
        with self.mode("honest"):
            status, message = check_bench.check(self.command, self.pin)
        self.assertEqual(status, 1)
        self.assertIn("the signature is 42, the pin 41", message)
        self.assertIn("bench expect 41 differs from the signature 42", message)

    def test_a_bench_that_ignores_expect_fails(self):
        # Exit status 0 is not enough: the engine must say the pin is its signature.
        check_bench.write_pin(self.pin, 42)
        with self.mode("ignores"):
            status, _ = check_bench.check(self.command, self.pin)
        self.assertEqual(status, 1)

    def test_a_bench_that_says_ok_to_another_signature_fails(self):
        # The printed signature must be the pin too, whatever the engine says of --expect.
        check_bench.write_pin(self.pin, 41)
        with self.mode("liar"):
            status, message = check_bench.check(self.command, self.pin)
        self.assertEqual(status, 1)
        self.assertIn("the signature is 42, the pin 41", message)

    def test_a_bench_that_exits_nonzero_fails(self):
        # Its lines and its `ok` are right, but its exit status says it failed: the check fails.
        check_bench.write_pin(self.pin, 42)
        with self.mode("okfails"):
            status, message = check_bench.check(self.command, self.pin)
        self.assertEqual(status, 1)
        self.assertIn("exit status 1", message)

    def test_a_bench_that_prints_nothing_fails(self):
        check_bench.write_pin(self.pin, 42)
        with self.mode("silent"):
            status, message = check_bench.check(self.command, self.pin)
        self.assertEqual(status, 1)
        self.assertIn("not printed", message)

    def test_an_engine_that_cannot_run_is_an_error(self):
        check_bench.write_pin(self.pin, 42)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            status = check_bench.main(["--exe", str(self.root / "no-such-engine"), "--pin", str(self.pin)])
        self.assertEqual(status, 2)
        self.assertIn("check_bench: error: cannot run", out.getvalue())

    def test_no_pin_is_an_error(self):
        out = io.StringIO()
        with self.mode("honest"), contextlib.redirect_stdout(out):
            status = check_bench.main(["--exe", sys.executable, "--pin", str(self.root / "none.txt")])
        self.assertEqual(status, 2)
        self.assertIn("check_bench: error: cannot read the pin", out.getvalue())


class RecordTests(Base):
    def test_record_writes_the_signature(self):
        with self.mode("honest"):
            status, _ = check_bench.record(self.command, self.pin)
        self.assertEqual(status, 0)
        self.assertEqual(check_bench.read_pin(self.pin), 42)
        # And the check then passes.
        with self.mode("honest"):
            self.assertEqual(check_bench.check(self.command, self.pin)[0], 0)

    def test_record_refuses_a_bad_run_and_keeps_the_pin(self):
        for mode in ["silent", "two", "fails"]:
            with self.subTest(mode=mode):
                check_bench.write_pin(self.pin, 5)
                with self.mode(mode):
                    with self.assertRaises(check_bench.BenchError):
                        check_bench.record(self.command, self.pin)
                self.assertEqual(check_bench.read_pin(self.pin), 5)


if __name__ == "__main__":
    unittest.main()

"""Tests of tools/check_selfplay.py: the two pins read and written, the settings and the slice's
checksum read from a run's lines, and the checks (the slice, the short run) and the recording against
a stand-in for the tool.

The stand-in is a small Python program written here, run as `python stand_in.py --slice ...`; how
it answers is set by the environment variables STAND_IN and STAND_IN_SHORT (see STAND_IN below).
Run: python -m unittest discover -s tools/tests.
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

TOOL = Path(__file__).resolve().parent.parent / "check_selfplay.py"
spec = importlib.util.spec_from_file_location("check_selfplay", TOOL)
check_selfplay = importlib.util.module_from_spec(spec)
sys.modules["check_selfplay"] = check_selfplay
spec.loader.exec_module(check_selfplay)

# A stand-in for `fractal-selfplay --slice`. Given `--cap-boards 60` it is the short run: its cap
# line says 60 boards and its slice checksum is 24; otherwise it is the slice, checksum 42. Its mode
# is STAND_IN, or STAND_IN_SHORT for the short run when that is set. "honest" answers as the tool
# does; "silent" prints nothing; "two" prints two slice lines; "undecided" prints its lines and
# exits 1 (a game undecided); "crash" exits 2; "seed" prints another seed; "noslice" prints a header
# and no slice line; "noargs" exits 2 unless given --slice, --no-recheck and --records; "moved"
# prints the checksum one more (43, or 25 for the short run); "ignorecap" answers as the slice even
# when given the cap; "hang" sleeps 10 s before answering honestly.
STAND_IN = """\
import os, sys, time
args = sys.argv[1:]
short = "--cap-boards" in args and args[args.index("--cap-boards") + 1:][:1] == ["60"]
mode = os.environ.get("STAND_IN", "honest")
if short and os.environ.get("STAND_IN_SHORT"):
    mode = os.environ["STAND_IN_SHORT"]
if mode == "ignorecap":
    short = False
if mode == "hang":
    time.sleep(10)
if mode == "noargs" and not ("--slice" in args and "--no-recheck" in args and "--records" in args):
    sys.exit(2)
if mode == "crash":
    print("fractal-selfplay: error", file=sys.stderr)
    sys.exit(2)
checksum = (24 if short else 42) + (1 if mode == "moved" else 0)
if mode != "silent":
    print("fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp)")
    print("commit           abc")
    print("machine          a laptop (not in any checksum)")
    print("net              bootstrap (spec 8.1)")
    print("seed             " + ("7" if mode == "seed" else "20261205"))
    print("cap              200 turns or " + ("60" if short else "400") + " boards")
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
        print("slice checksum %d over 40 games (every 25th)" % checksum)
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
SHORT_SETTINGS = dict(SETTINGS, cap="200 turns or 60 boards")


class Base(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)
        self.stand_in = self.root / "stand_in.py"
        self.stand_in.write_text(STAND_IN, encoding="utf-8")
        self.command = [sys.executable, str(self.stand_in)]
        self.pin = self.root / "selfplay-slice.txt"
        self.short_pin = self.root / "selfplay-slice-short.txt"

    def tearDown(self):
        self.dir.cleanup()

    def mode(self, name, short=None):
        values = {"STAND_IN": name, "STAND_IN_SHORT": short or ""}
        return mock.patch.dict(os.environ, values)

    def recorded(self, slice_sum=42, short_sum=24, beside=None):
        """Both pins as an honest recording writes them, or with the numbers given."""
        check_selfplay.write_pin(self.pin, slice_sum, SETTINGS)
        check_selfplay.write_short_pin(self.short_pin, short_sum, SHORT_SETTINGS, slice_sum if beside is None else beside)

    def check(self, short=False, timeout=check_selfplay.TIMEOUT_SECONDS):
        return check_selfplay.check(self.command, "records", self.pin, self.short_pin, short=short, timeout=timeout)

    def record(self, timeout=check_selfplay.TIMEOUT_SECONDS):
        return check_selfplay.record(self.command, "records", self.pin, self.short_pin, timeout=timeout)

    def main(self, *extra):
        """main with --exe the stand-in, run through this Python, and the two temporary pins."""
        real_run = check_selfplay.run

        def via_python(command, timeout):
            return real_run([sys.executable] + command, timeout)
        out = io.StringIO()
        with contextlib.redirect_stdout(out), mock.patch.object(check_selfplay, "run", via_python):
            status = check_selfplay.main(["--exe", str(self.stand_in), "--records", "r", "--pin", str(self.pin),
                                          "--short-pin", str(self.short_pin), *extra])
        return status, out.getvalue()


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


class ShortPinTests(Base):
    def test_short_pin_reads_back_with_its_header_and_beside_line(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, 42)
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (24, SHORT_SETTINGS, 42))
        text = self.short_pin.read_text(encoding="utf-8")
        self.assertTrue(text.startswith("# The checksum of the short run"))
        self.assertTrue(text.endswith("slice 24\nbeside 42\n"))

    def test_short_pin_header_says_what_it_is_and_is_not(self):
        header = " ".join(check_selfplay.SHORT_PIN_HEADER.replace("#", " ").split())
        for words in ("the 40 games with g mod 25 == 0 played to 60 boards", "CI's build jobs run it on every push",
                      "It is not NM16's slice", "what a game does past 60 boards is not in it",
                      "Recorded only by `--record`, which records the slice and this pin together"):
            self.assertIn(words, header)

    def test_short_pin_without_a_beside_line_is_an_error(self):
        check_selfplay.write_pin(self.short_pin, 24, SHORT_SETTINGS)
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "0 beside lines"):
            check_selfplay.read_short_pin(self.short_pin)

    def test_short_pin_with_two_beside_lines_is_an_error(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, 42)
        self.short_pin.write_text(self.short_pin.read_text(encoding="utf-8") + "beside 43\n", encoding="utf-8")
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "2 beside lines"):
            check_selfplay.read_short_pin(self.short_pin)

    def test_slice_pin_with_a_beside_line_is_an_error(self):
        check_selfplay.write_pin(self.pin, 42, SETTINGS)
        self.pin.write_text(self.pin.read_text(encoding="utf-8") + "beside 42\n", encoding="utf-8")
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "not a line of the pin"):
            check_selfplay.read_pin(self.pin)

    def test_both_pins_hold_the_same_setting_keys(self):
        self.recorded()
        self.assertEqual(set(check_selfplay.read_pin(self.pin)[1]), set(check_selfplay.read_short_pin(self.short_pin)[1]))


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

    def test_the_short_runs_arguments_are_the_slices_with_one_cap(self):
        self.assertEqual(check_selfplay.SHORT_CAP_BOARDS, 60)
        self.assertEqual(check_selfplay.SHORT_ARGUMENTS, check_selfplay.ARGUMENTS + ["--cap-boards", "60"])
        self.assertEqual(check_selfplay.TIMEOUT_SECONDS, 5400)


class CheckTests(Base):
    def test_honest_matching_pin_passes(self):
        self.recorded()
        with self.mode("honest"):
            status, message = self.check()
        self.assertEqual(status, 0, message)
        self.assertEqual(message, "check_selfplay: the slice checksum is 42, as pinned (selfplay-slice.txt)")

    def test_the_slice_arguments_are_passed(self):
        self.recorded()
        with self.mode("noargs"):
            status, _ = self.check()
        self.assertEqual(status, 0)

    def test_other_checksum_fails(self):
        self.recorded(slice_sum=41)
        with self.mode("honest"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("the slice against selfplay-slice.txt: the slice checksum is 42, the pin 41", message)

    def test_other_setting_fails(self):
        self.recorded()
        with self.mode("seed"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("setting seed", message)

    def test_undecided_slice_fails_even_with_the_pinned_checksum(self):
        self.recorded()
        with self.mode("undecided"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("a game of the slice ended undecided or had a fault", message)

    def test_errors_of_the_run(self):
        self.recorded()
        for mode in ("silent", "two", "crash", "noslice"):
            with self.subTest(mode=mode), self.mode(mode):
                with self.assertRaisesRegex(check_selfplay.SelfplayError, r"^the slice \(held to selfplay-slice.txt\)"):
                    self.check()

    def test_the_slice_check_wants_the_short_pin(self):
        # The plain check holds the pair, so a missing short pin is an error, never a silent pass.
        check_selfplay.write_pin(self.pin, 42, SETTINGS)
        with self.mode("honest"), self.assertRaisesRegex(check_selfplay.SelfplayError, "selfplay-slice-short.txt"):
            self.check()


class ShortCheckTests(Base):
    def test_honest_short_run_passes_against_the_short_pin(self):
        self.recorded()
        with self.mode("honest"):
            status, message = self.check(short=True)
        self.assertEqual(status, 0, message)
        self.assertIn("the short run's slice checksum is 24, as pinned (selfplay-slice-short.txt", message)

    def test_the_short_run_passes_the_cap(self):
        # The stand-in answers the slice's checksum and cap unless given --cap-boards 60.
        self.recorded()
        with self.mode("noargs"):
            status, message = self.check(short=True)
        self.assertEqual(status, 0, message)
        with self.mode("ignorecap"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1)
        self.assertIn("setting cap", message)

    def test_the_short_run_is_held_to_the_short_pin_not_the_slices(self):
        # The slice's pin holds the short run's own number and settings; the short pin another number.
        check_selfplay.write_pin(self.pin, 24, SHORT_SETTINGS)
        check_selfplay.write_short_pin(self.short_pin, 23, SHORT_SETTINGS, 24)
        with self.mode("honest"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1)
        self.assertIn("the short run against selfplay-slice-short.txt: the slice checksum is 24, the pin 23", message)

    def test_other_short_checksum_fails(self):
        self.recorded(short_sum=23)
        with self.mode("honest"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1)
        self.assertIn("the slice checksum is 24, the pin 23", message)

    def test_undecided_short_run_fails(self):
        self.recorded()
        with self.mode("honest", short="undecided"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1)
        self.assertIn("a game of the short run ended undecided or had a fault", message)

    def test_errors_of_the_short_run_name_it_and_its_pin(self):
        self.recorded()
        for mode in ("silent", "two", "crash", "noslice"):
            with self.subTest(mode=mode), self.mode("honest", short=mode):
                with self.assertRaisesRegex(check_selfplay.SelfplayError,
                                            r"^the short run \(held to selfplay-slice-short.txt\)"):
                    self.check(short=True)

    def test_the_short_check_wants_the_slices_pin(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, 42)
        with self.mode("honest"), self.assertRaisesRegex(check_selfplay.SelfplayError, "selfplay-slice.txt"):
            self.check(short=True)


class PairTests(Base):
    def test_both_checks_fail_when_the_pins_do_not_agree(self):
        # The short pin recorded beside another slice checksum than the slice pin holds: each run
        # matches its own pin, and each check fails on the pair.
        self.recorded(beside=41)
        for short in (False, True):
            with self.subTest(short=short), self.mode("honest"):
                status, message = self.check(short=short)
                self.assertEqual(status, 1, message)
                self.assertIn("the pins do not agree: selfplay-slice-short.txt was recorded beside the slice checksum 41, "
                              "and selfplay-slice.txt holds 42", message)

    def test_a_run_at_one_cap_fails_against_the_other_pin_on_its_cap_line(self):
        # Each pin holds the other run's cap and otherwise its own run's number and settings: the
        # only problem is the cap line.
        check_selfplay.write_pin(self.pin, 42, SHORT_SETTINGS)
        check_selfplay.write_short_pin(self.short_pin, 24, SETTINGS, 42)
        for short, run in ((False, "the slice"), (True, "the short run")):
            with self.subTest(short=short), self.mode("honest"):
                status, message = self.check(short=short)
                self.assertEqual(status, 1, message)
                problems = [l for l in message.splitlines() if l.startswith(f"check_selfplay: {run} against")]
                self.assertEqual(len(problems), 1, message)
                self.assertIn("setting cap", problems[0])


class TimeoutTests(Base):
    def test_a_run_past_the_limit_is_an_error_naming_the_run(self):
        self.recorded()
        for short, name in ((False, "the slice"), (True, "the short run")):
            with self.subTest(short=short), self.mode("hang"):
                began = time.monotonic()
                with self.assertRaisesRegex(check_selfplay.SelfplayError, f"^{name} .*past the limit of 0.5 s"):
                    self.check(short=short, timeout=0.5)
                self.assertLess(time.monotonic() - began, 8)

    def test_main_passes_the_limit_and_exits_2(self):
        self.recorded()
        with self.mode("hang"):
            status, out = self.main("--timeout", "0.5")
        self.assertEqual(status, 2)
        self.assertIn("past the limit of 0.5 s", out)

    def test_the_default_limit_is_5400_seconds(self):
        seen = {}

        def fake_check(*args, **kwargs):
            seen.update(kwargs)
            return 0, "ok"
        with mock.patch.object(check_selfplay, "check", fake_check):
            self.main()
        self.assertEqual(seen["timeout"], 5400)

    def test_a_limit_that_is_not_a_positive_number_is_refused(self):
        for value in ("0", "-1", "soon"):
            with self.subTest(value=value), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as raised:
                    self.main("--timeout", value)
                self.assertEqual(raised.exception.code, 2)

    def test_no_flag_sets_the_cap(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.main("--short", "--cap-boards", "100")


class RecordTests(Base):
    def test_record_writes_the_pin(self):
        with self.mode("honest"):
            status, message = self.record()
        self.assertEqual(status, 0, message)
        self.assertEqual(check_selfplay.read_pin(self.pin), (42, SETTINGS))

    def test_record_writes_both_pins_the_short_one_beside_the_slice(self):
        with self.mode("honest"):
            status, message = self.record()
        self.assertEqual(status, 0, message)
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (24, SHORT_SETTINGS, 42))
        self.assertIn("recorded the short run's slice checksum 24", message)
        with self.mode("honest"):
            self.assertEqual(self.check()[0], 0)
            self.assertEqual(self.check(short=True)[0], 0)

    def test_record_again_writes_the_new_beside_line(self):
        with self.mode("honest"):
            self.record()
        with self.mode("moved"):
            status, message = self.record()
        self.assertEqual(status, 0, message)
        self.assertEqual(check_selfplay.read_pin(self.pin)[0], 43)
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (25, SHORT_SETTINGS, 43))

    def test_undecided_slice_is_not_recorded(self):
        with self.mode("undecided"):
            status, message = self.record()
        self.assertEqual(status, 1)
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())
        self.assertIn("not recorded", message)

    def test_an_undecided_short_run_writes_neither_pin(self):
        with self.mode("honest", short="undecided"):
            status, message = self.record()
        self.assertEqual(status, 1)
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())
        self.assertIn("a game of the short run ended undecided", message)

    def test_neither_pin_changes_when_a_run_fails(self):
        # Pins already recorded stay as they were, byte for byte, whichever run fails and however.
        cases = [(m, None) for m in ("undecided", "crash", "silent", "noslice", "two")] + \
                [("honest", m) for m in ("undecided", "crash", "silent", "noslice", "two")]
        for slice_mode, short_mode in cases:
            with self.subTest(slice=slice_mode, short=short_mode):
                self.recorded(slice_sum=7, short_sum=8)
                before = (self.pin.read_bytes(), self.short_pin.read_bytes())
                with self.mode(slice_mode, short=short_mode):
                    try:
                        status, _ = self.record()
                        self.assertEqual(status, 1)
                    except check_selfplay.SelfplayError:
                        pass
                self.assertEqual((self.pin.read_bytes(), self.short_pin.read_bytes()), before)

    def test_a_short_run_past_the_limit_writes_neither_pin(self):
        with self.mode("honest", short="hang"):
            with self.assertRaisesRegex(check_selfplay.SelfplayError, "^the short run .*past the limit"):
                self.record(timeout=0.5)
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())

    def test_a_short_run_without_its_cap_is_not_recorded(self):
        with self.mode("honest", short="ignorecap"):
            with self.assertRaisesRegex(check_selfplay.SelfplayError, "not the slice's with another cap"):
                self.record()
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())

    def test_main_checks_and_records_through_the_stand_in(self):
        with self.mode("honest"):
            self.assertEqual(self.main("--record")[0], 0)
            status, out = self.main()
            self.assertEqual(status, 0, out)
            status, out = self.main("--short")
            self.assertEqual(status, 0, out)
        self.assertIn("the short run's slice checksum is 24, as pinned", out)
        with self.mode("moved"):
            self.assertEqual(self.main("--short")[0], 1)

    def test_short_and_record_together_are_refused(self):
        with self.mode("honest"):
            status, out = self.main("--short", "--record")
        self.assertEqual(status, 2)
        self.assertIn("--short is a check only", out)
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())

    def test_main_exit_statuses(self):
        self.recorded()
        out = io.StringIO()
        with self.mode("honest"), contextlib.redirect_stdout(out):
            self.assertEqual(check_selfplay.main(["--exe", sys.executable, "--records", "r", "--pin", str(self.pin),
                                                  "--short-pin", str(self.short_pin)]), 2)
        with self.mode("crash"), contextlib.redirect_stdout(out):
            self.assertEqual(check_selfplay.main(["--exe", str(self.stand_in), "--records", "r", "--pin", str(self.root / "no"),
                                                  "--short-pin", str(self.short_pin)]), 2)

    def test_main_runs_each_check(self):
        self.recorded()
        calls = []

        def fake(command, records, pin, short_pin, **kwargs):
            calls.append((pin, short_pin, kwargs))
            return 0, "ok"
        with mock.patch.object(check_selfplay, "check", fake), mock.patch.object(check_selfplay, "record", fake):
            self.assertEqual(self.main()[0], 0)
            self.assertEqual(self.main("--short")[0], 0)
            self.assertEqual(self.main("--record")[0], 0)
        self.assertEqual([c[2].get("short") for c in calls], [False, True, None])
        self.assertTrue(all(c[0] == self.pin and c[1] == self.short_pin for c in calls))


if __name__ == "__main__":
    unittest.main()

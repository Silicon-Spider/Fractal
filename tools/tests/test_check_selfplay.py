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
# is STAND_IN, or STAND_IN_SHORT for the short run when that is set: words joined by "+", some with
# an argument after ":". "honest" answers as the tool does: 30 verdicts, 10 at the cap, exit 0.
# "undecided" (or "undecided:325,600") ends those games undecided (game 600 by default), prints the
# tool's closing lines for them and exits 1; "fault" (or "fault:25") gives those games a fault, the
# same way; "faultline" prints a `fault: game` line that the nm16 line does not count. "silent"
# prints nothing; "two" prints two slice lines; "crash" exits 2; "seed" prints another seed;
# "noslice" prints a header and no slice line; "noargs" exits 2 unless given --slice, --no-recheck
# and --records; "moved" prints the checksum one more (43, or 25 for the short run); "ignorecap"
# answers as the slice even when given the cap; "hang" sleeps 10 s before answering. The rest make
# a run whose closing lines do not agree: "exit:N" exits N whatever the games did; "words:met",
# "words:notmet" or "words:TEXT" end the nm16 line so; "nonm16" and "twonm16" print it never or
# twice; "count:N", "verdicts:N" and "played:N" put N in the line's counts; "unordered" prints the
# undecided games last first. "faultcount:N" puts N in the line's count of faults, whatever fault
# lines follow: a fault still, never an error.
STAND_IN = """\
import os, sys, time
args = sys.argv[1:]
short = "--cap-boards" in args and args[args.index("--cap-boards") + 1:][:1] == ["60"]
mode = os.environ.get("STAND_IN", "honest")
if short and os.environ.get("STAND_IN_SHORT"):
    mode = os.environ["STAND_IN_SHORT"]
tokens = dict((t.split(":", 1) + [""])[:2] for t in mode.split("+"))
def games(name, default):
    if name not in tokens:
        return []
    return [int(g) for g in (tokens[name] or default).split(",")]
if "ignorecap" in tokens:
    short = False
if "hang" in tokens:
    time.sleep(10)
if "noargs" in tokens and not ("--slice" in args and "--no-recheck" in args and "--records" in args):
    sys.exit(2)
if "crash" in tokens:
    print("fractal-selfplay: error", file=sys.stderr)
    sys.exit(2)
undecided = games("undecided", "600")
faults = games("fault", "25")
checksum = (24 if short else 42) + (1 if "moved" in tokens else 0)
status = 1 if undecided or faults or "faultline" in tokens else 0
if "silent" not in tokens:
    print("fractal-selfplay: NM16's self-play games (tools/bench/selfplay.hpp)")
    print("commit           abc")
    print("machine          a laptop (not in any checksum)")
    print("net              bootstrap (spec 8.1)")
    print("seed             " + ("7" if "seed" in tokens else "20261205"))
    print("cap              200 turns or " + ("60" if short else "400") + " boards")
    print("nodes            300 a turn")
    print("openings         k in 1..8")
    print("retries          4")
    print("budgets          generator 100000")
    print("engine           Threads 1, Hash 64 MiB")
    print("verdicts         cross-checked")
    print("undecided ends   not rechecked (--no-recheck)")
    print("game   0 | set-up Standard | ... | cap boards")
    print("data game=0 record=game 0 nodes 300")
    print("checksum 99 over 40 games (0 to 975)")
    if "noslice" not in tokens:
        print("slice checksum %d over 40 games (every 25th)" % checksum)
    if "two" in tokens:
        print("slice checksum 43 over 40 games (every 25th)")
    print("seconds          1.000 (for scale only)")
    count = int(tokens["count"]) if "count" in tokens else len(undecided)
    verdicts = int(tokens["verdicts"]) if "verdicts" in tokens else 30 - count - len(faults)
    played = int(tokens["played"]) if "played" in tokens else 40
    words = "NOT MET" if status else "every game played ended in a verdict or at the cap"
    if "words" in tokens:
        words = {"met": "every game played ended in a verdict or at the cap", "notmet": "NOT MET"}.get(tokens["words"], tokens["words"])
    fault_count = int(tokens["faultcount"]) if "faultcount" in tokens else len(faults)
    line = "nm16: %d of 1000 games: %d verdicts, 10 at the cap, %d undecided, %d faults: %s" % (
        played, verdicts, count, fault_count, words)
    if "nonm16" not in tokens:
        print(line)
    if "twonm16" in tokens:
        print(line)
    for g in faults:
        print("fault: game %d: T 5: the engine's turn (a turn) is illegal: no such move" % g)
    if "faultline" in tokens:
        print("fault: game 50: a fault beside another end")
    for g in (undecided[::-1] if "unordered" in tokens else undecided):
        print("undecided: game %d (game %d nodes 333 | source set-up Small)" % (g, g))
    print("complete 40 games")
if "exit" in tokens:
    status = int(tokens["exit"])
sys.exit(status)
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
# How the stand-in's forty games end: honestly, and with game 600 undecided ("undecided").
ENDS = check_selfplay.Ends(30, 10, ())
ENDS_600 = check_selfplay.Ends(29, 10, (600,))
ENDS_325_600 = check_selfplay.Ends(28, 10, (325, 600))
MET_LINE = "nm16: 40 of 1000 games: 30 verdicts, 10 at the cap, 0 undecided, 0 faults: every game played ended in a verdict or at the cap\n"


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

    def recorded(self, slice_sum=42, short_sum=24, beside=None, ends=ENDS, short_ends=ENDS):
        """Both pins as an honest recording writes them, or with the numbers and the ends given."""
        check_selfplay.write_pin(self.pin, slice_sum, SETTINGS, ends)
        check_selfplay.write_short_pin(self.short_pin, short_sum, SHORT_SETTINGS, short_ends,
                                       slice_sum if beside is None else beside)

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
        check_selfplay.write_pin(self.pin, 1234567890123456789, SETTINGS, ENDS)
        self.assertEqual(check_selfplay.read_pin(self.pin), (1234567890123456789, SETTINGS, ENDS))
        self.assertTrue(self.pin.read_text(encoding="utf-8").startswith("# The checksum of NM16's self-play slice"))

    def test_pin_with_two_slice_lines_is_an_error(self):
        check_selfplay.write_pin(self.pin, 1, SETTINGS, ENDS)
        self.pin.write_text(self.pin.read_text(encoding="utf-8") + "slice 2\n", encoding="utf-8")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.pin)

    def test_pin_missing_a_setting_is_an_error(self):
        check_selfplay.write_pin(self.pin, 1, SETTINGS, ENDS)
        text = "".join(l for l in self.pin.read_text(encoding="utf-8").splitlines(True) if not l.startswith("setting seed"))
        self.pin.write_text(text, encoding="utf-8")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.pin)

    def test_pin_with_a_stray_line_is_an_error(self):
        check_selfplay.write_pin(self.pin, 1, SETTINGS, ENDS)
        self.pin.write_text(self.pin.read_text(encoding="utf-8") + "waive everything\n", encoding="utf-8")
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.pin)

    def test_pin_giving_a_setting_twice_is_an_error(self):
        # Twice with the same text and twice with another: neither is a pin (the first would hide
        # nothing, the second would let a reader take either value).
        for value in (SETTINGS["seed"], "7"):
            check_selfplay.write_pin(self.pin, 1, SETTINGS, ENDS)
            self.pin.write_text(self.pin.read_text(encoding="utf-8") + f"setting seed {value}\n", encoding="utf-8")
            with self.assertRaisesRegex(check_selfplay.SelfplayError, "seed is given twice"):
                check_selfplay.read_pin(self.pin)

    def test_absent_pin_is_an_error(self):
        with self.assertRaises(check_selfplay.SelfplayError):
            check_selfplay.read_pin(self.root / "absent.txt")


    def test_a_pin_that_is_not_utf8_is_an_error_not_a_traceback(self):
        self.recorded()
        self.pin.write_bytes(b"slice 42\n\xff\xfe not text\n")
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "cannot read the pin"):
            check_selfplay.read_pin(self.pin)
        with self.mode("honest"):
            status, out = self.main()
        self.assertEqual(status, 2, out)
        self.assertIn("check_selfplay: error: cannot read the pin", out)


class ShortPinTests(Base):
    def test_short_pin_reads_back_with_its_header_and_beside_line(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, ENDS, 42)
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (24, SHORT_SETTINGS, ENDS, 42))
        text = self.short_pin.read_text(encoding="utf-8")
        self.assertTrue(text.startswith("# The checksum of the short run"))
        self.assertTrue(text.endswith("slice 24\nends 30 verdicts, 10 at the cap, 0 undecided\nbeside 42\n"))

    def test_short_pin_header_says_what_it_is_and_is_not(self):
        header = " ".join(check_selfplay.SHORT_PIN_HEADER.replace("#", " ").split())
        for words in ("the 40 games with g mod 25 == 0 played to 60 boards", "CI's build jobs run it on every push",
                      "It is not NM16's slice", "what a game does past 60 boards is not in it",
                      "Recorded only by `--record`, which records the slice and this pin together"):
            self.assertIn(words, header)

    def test_short_pin_without_a_beside_line_is_an_error(self):
        check_selfplay.write_pin(self.short_pin, 24, SHORT_SETTINGS, ENDS)
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "0 beside lines"):
            check_selfplay.read_short_pin(self.short_pin)

    def test_short_pin_with_two_beside_lines_is_an_error(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, ENDS, 42)
        self.short_pin.write_text(self.short_pin.read_text(encoding="utf-8") + "beside 43\n", encoding="utf-8")
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "2 beside lines"):
            check_selfplay.read_short_pin(self.short_pin)

    def test_slice_pin_with_a_beside_line_is_an_error(self):
        check_selfplay.write_pin(self.pin, 42, SETTINGS, ENDS)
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
        self.assertEqual((check_selfplay.SLICE_GAMES, check_selfplay.SLICE_STEP), (40, 25))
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

    def test_an_undecided_end_the_pin_does_not_name_fails_even_with_the_pinned_checksum(self):
        self.recorded()
        with self.mode("undecided"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("the slice against selfplay-slice.txt: game 600 ended undecided, and the pin does not name it", message)
        self.assertIn("its games ended 29 verdicts, 10 at the cap, 1 undecided, and the pin holds 30 verdicts, 10 at the "
                      "cap, 0 undecided", message)
        self.assertNotIn("as pinned", message)

    def test_errors_of_the_run(self):
        self.recorded()
        for mode in ("silent", "two", "crash", "noslice"):
            with self.subTest(mode=mode), self.mode(mode):
                with self.assertRaisesRegex(check_selfplay.SelfplayError, r"^the slice \(held to selfplay-slice.txt\)"):
                    self.check()

    def test_the_slice_check_wants_the_short_pin(self):
        # The plain check holds the pair, so a missing short pin is an error, never a silent pass.
        check_selfplay.write_pin(self.pin, 42, SETTINGS, ENDS)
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
        check_selfplay.write_pin(self.pin, 24, SHORT_SETTINGS, ENDS)
        check_selfplay.write_short_pin(self.short_pin, 23, SHORT_SETTINGS, ENDS, 24)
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

    def test_an_undecided_end_the_short_pin_does_not_name_fails(self):
        self.recorded()
        with self.mode("honest", short="undecided"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1)
        self.assertIn("the short run against selfplay-slice-short.txt: game 600 ended undecided, and the pin does not "
                      "name it", message)

    def test_errors_of_the_short_run_name_it_and_its_pin(self):
        self.recorded()
        for mode in ("silent", "two", "crash", "noslice"):
            with self.subTest(mode=mode), self.mode("honest", short=mode):
                with self.assertRaisesRegex(check_selfplay.SelfplayError,
                                            r"^the short run \(held to selfplay-slice-short.txt\)"):
                    self.check(short=True)

    def test_the_short_check_wants_the_slices_pin(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, ENDS, 42)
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

    def test_both_checks_fail_when_the_short_pin_names_a_game_the_slices_pin_does_not(self):
        # Such a pair is never written by --record; a hand edit or a bad merge makes one. Each run
        # here is as its own pin holds it, checksum, ends and `beside`, so the pair is the one fault.
        self.recorded(short_ends=ENDS_600)
        want = ("the pins do not agree: selfplay-slice-short.txt names game 600 as undecided and selfplay-slice.txt does "
                "not, where a game undecided in the short run is undecided in the slice; both are recorded together, by "
                "--record")
        with self.mode("honest", short="undecided"):
            status, message = self.check()
            self.assertEqual(status, 1, message)
            self.assertIn("check_selfplay: the slice against selfplay-slice.txt: " + want, message)
            self.assertNotIn("as pinned", message)
            status, message = self.check(short=True)
            self.assertEqual(status, 1, message)
            self.assertIn("check_selfplay: the short run against selfplay-slice-short.txt: " + want, message)
            self.assertNotIn("as pinned", message)
        self.recorded(ends=ENDS_600, short_ends=ENDS_325_600)
        with self.mode("undecided", short="undecided:325,600"):
            for short in (False, True):
                status, message = self.check(short=short)
                self.assertEqual(status, 1, message)
                self.assertIn("names game 325 as undecided and selfplay-slice.txt does not", message)

    def test_a_short_pin_that_names_some_of_the_slices_games_agrees(self):
        self.recorded(ends=ENDS_325_600, short_ends=ENDS_600)
        with self.mode("undecided:325,600", short="undecided"):
            for short in (False, True):
                status, message = self.check(short=short)
                self.assertEqual(status, 0, message)

    def test_a_run_at_one_cap_fails_against_the_other_pin_on_its_cap_line(self):
        # Each pin holds the other run's cap and otherwise its own run's number and settings: the
        # only problem is the cap line.
        check_selfplay.write_pin(self.pin, 42, SHORT_SETTINGS, ENDS)
        check_selfplay.write_short_pin(self.short_pin, 24, SETTINGS, ENDS, 42)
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
        self.assertEqual(check_selfplay.read_pin(self.pin), (42, SETTINGS, ENDS))

    def test_record_writes_both_pins_the_short_one_beside_the_slice(self):
        with self.mode("honest"):
            status, message = self.record()
        self.assertEqual(status, 0, message)
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (24, SHORT_SETTINGS, ENDS, 42))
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
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (25, SHORT_SETTINGS, ENDS, 43))

    def test_a_slice_with_a_fault_is_not_recorded(self):
        with self.mode("fault"):
            status, message = self.record()
        self.assertEqual(status, 1)
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())
        self.assertIn("not recorded: a game of the slice had a fault, and a fault is never recorded", message)
        self.assertIn("fault: game 25", message)

    def test_a_short_run_with_a_fault_writes_neither_pin(self):
        with self.mode("honest", short="fault"):
            status, message = self.record()
        self.assertEqual(status, 1)
        self.assertFalse(self.pin.exists())
        self.assertFalse(self.short_pin.exists())
        self.assertIn("not recorded: a game of the short run had a fault", message)

    def test_neither_pin_changes_when_a_run_fails(self):
        # Pins already recorded stay as they were, byte for byte, whichever run fails and however.
        modes = ("fault", "undecided+fault", "faultline", "crash", "silent", "noslice", "two", "nonm16", "undecided+exit:0",
                 "exit:1", "undecided+count:0", "undecided:601")
        cases = [(m, None) for m in modes] + [("honest", m) for m in modes] + [("honest", "undecided")]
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


class PinEndsTests(Base):
    """The pins' `ends` line and `undecided G` lines (the owner's ruling of 24 December 2026)."""

    def test_a_pin_names_each_undecided_game_and_reads_back(self):
        check_selfplay.write_pin(self.pin, 42, SETTINGS, ENDS_325_600)
        text = self.pin.read_text(encoding="utf-8")
        self.assertTrue(text.endswith("slice 42\nends 28 verdicts, 10 at the cap, 2 undecided\nundecided 325\nundecided 600\n"))
        self.assertEqual(check_selfplay.read_pin(self.pin), (42, SETTINGS, ENDS_325_600))

    def test_a_short_pin_names_its_undecided_games_before_its_beside_line(self):
        check_selfplay.write_short_pin(self.short_pin, 24, SHORT_SETTINGS, ENDS_600, 42)
        text = self.short_pin.read_text(encoding="utf-8")
        self.assertTrue(text.endswith("slice 24\nends 29 verdicts, 10 at the cap, 1 undecided\nundecided 600\nbeside 42\n"))
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (24, SHORT_SETTINGS, ENDS_600, 42))

    def test_a_pin_with_no_undecided_game_has_its_ends_line_and_no_more(self):
        check_selfplay.write_pin(self.pin, 42, SETTINGS, ENDS)
        lines = [l for l in self.pin.read_text(encoding="utf-8").splitlines() if not l.startswith(("#", "setting "))]
        self.assertEqual(lines, ["slice 42", "ends 30 verdicts, 10 at the cap, 0 undecided"])

    def edited(self, path, ends, change):
        """The pin as written with `ends`, then its lines changed by `change` (a list of lines in, one out)."""
        if path == self.pin:
            check_selfplay.write_pin(path, 42, SETTINGS, ends)
        else:
            check_selfplay.write_short_pin(path, 24, SHORT_SETTINGS, ends, 42)
        path.write_text("".join(l + "\n" for l in change(path.read_text(encoding="utf-8").splitlines())), encoding="utf-8")

    def test_a_pin_of_the_form_before_the_ends_is_an_error_in_both_checks(self):
        # A pin recorded before 24 December 2026 has no `ends` line: it is recorded again, never read as clean.
        for path, read in ((self.pin, check_selfplay.read_pin), (self.short_pin, check_selfplay.read_short_pin)):
            with self.subTest(path=path.name):
                self.edited(path, ENDS, lambda lines: [l for l in lines if not l.startswith("ends ")])
                with self.assertRaisesRegex(check_selfplay.SelfplayError, "0 ends lines, not 1 .*recorded again with --record"):
                    read(path)
        self.recorded()
        self.edited(self.pin, ENDS, lambda lines: [l for l in lines if not l.startswith("ends ")])
        for short in (False, True):
            with self.subTest(short=short), self.mode("honest"):
                with self.assertRaisesRegex(check_selfplay.SelfplayError, "0 ends lines"):
                    self.check(short=short)

    def test_a_pin_with_two_ends_lines_is_an_error(self):
        self.edited(self.pin, ENDS, lambda lines: lines + ["ends 30 verdicts, 10 at the cap, 0 undecided"])
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "2 ends lines"):
            check_selfplay.read_pin(self.pin)

    def test_an_ends_line_must_count_forty_games(self):
        for line in ("ends 30 verdicts, 9 at the cap, 0 undecided", "ends 30 verdicts, 10 at the cap, 1 undecided"):
            with self.subTest(line=line):
                self.edited(self.pin, ENDS, lambda lines, line=line: [line if l.startswith("ends ") else l for l in lines])
                with self.assertRaisesRegex(check_selfplay.SelfplayError, "the ends line counts (39|41) games, not 40"):
                    check_selfplay.read_pin(self.pin)

    def test_an_ends_line_in_other_words_is_not_a_line_of_the_pin(self):
        for line in ("ends 30 verdicts, 10 at the cap", "ends 30 verdicts, 10 at the cap, 0 undecided, 0 faults",
                     "ends clean", "undecided 600 and others", "undecided: game 600"):
            with self.subTest(line=line):
                self.edited(self.pin, ENDS, lambda lines, line=line: lines + [line])
                with self.assertRaisesRegex(check_selfplay.SelfplayError, "not a line of the pin"):
                    check_selfplay.read_pin(self.pin)

    def test_the_undecided_lines_must_be_as_many_as_the_ends_line_counts(self):
        # One named where none is counted, and none named where one is counted.
        self.edited(self.pin, ENDS, lambda lines: lines + ["undecided 600"])
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "1 undecided lines, where the ends line counts 0"):
            check_selfplay.read_pin(self.pin)
        self.edited(self.pin, ENDS_600, lambda lines: [l for l in lines if not l.startswith("undecided ")])
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "0 undecided lines, where the ends line counts 1"):
            check_selfplay.read_pin(self.pin)

    def test_the_undecided_games_ascend_each_once(self):
        for games in ((600, 325), (600, 600)):
            with self.subTest(games=games):
                self.edited(self.pin, ENDS_325_600, lambda lines, games=games:
                            [l for l in lines if not l.startswith("undecided ")] + [f"undecided {g}" for g in games])
                with self.assertRaisesRegex(check_selfplay.SelfplayError, "not in ascending order, each once"):
                    check_selfplay.read_pin(self.pin)

    def test_an_undecided_game_is_one_of_the_slices(self):
        for game in (601, 46, 1000, 1025):
            with self.subTest(game=game):
                self.edited(self.pin, ENDS_600, lambda lines, game=game:
                            [f"undecided {game}" if l.startswith("undecided ") else l for l in lines])
                with self.assertRaisesRegex(check_selfplay.SelfplayError, f"game {game} is not one of the slice's"):
                    check_selfplay.read_pin(self.pin)
        for game in (0, 25, 975):
            with self.subTest(game=game):
                check_selfplay.write_pin(self.pin, 42, SETTINGS, check_selfplay.Ends(29, 10, (game,)))
                self.assertEqual(check_selfplay.read_pin(self.pin)[2].undecided, (game,))

    def test_the_headers_say_what_an_undecided_line_means(self):
        header = " ".join(check_selfplay.PIN_HEADER.replace("#", " ").split())
        for words in ("each line `undecided G` names a game that ended undecided", "NM16's clause is NOT MET",
                      "the check says so at every run", "this pin holds NE4, and the 1,000 games hold the clause",
                      "Never edited by hand"):
            self.assertIn(words, header)
        short = " ".join(check_selfplay.SHORT_PIN_HEADER.replace("#", " ").split())
        self.assertIn("each line `undecided G` names a game that ended undecided before 60 boards", short)

    def test_named(self):
        self.assertEqual(check_selfplay.named((600,)), "game 600")
        self.assertEqual(check_selfplay.named((325, 600)), "games 325 and 600")
        self.assertEqual(check_selfplay.named((25, 325, 600)), "games 25, 325 and 600")


class OutcomeTests(unittest.TestCase):
    """A run's closing lines read: the nm16 line, the undecided and fault lines, and the exit status."""

    NOT_MET = "nm16: 40 of 1000 games: %d verdicts, %d at the cap, %d undecided, %d faults: NOT MET\n"

    def test_a_run_with_every_game_decided(self):
        self.assertEqual(check_selfplay.outcome_of(MET_LINE, 0), check_selfplay.Outcome(ENDS, ()))

    def test_undecided_games_are_read_by_number(self):
        text = self.NOT_MET % (29, 10, 1, 0) + "undecided: game 600 (game 600 nodes 333 | source set-up Small)\n"
        self.assertEqual(check_selfplay.outcome_of(text, 1), check_selfplay.Outcome(ENDS_600, ()))
        text = self.NOT_MET % (28, 10, 2, 0) + "undecided: game 325 (x)\nundecided: game 600 (y)\n"
        self.assertEqual(check_selfplay.outcome_of(text, 1), check_selfplay.Outcome(ENDS_325_600, ()))

    def test_the_headers_undecided_ends_line_is_not_a_game(self):
        text = "undecided ends   not rechecked (--no-recheck)\nundecided ends   rechecked by the detector under 600 nodes\n" + MET_LINE
        self.assertEqual(check_selfplay.outcome_of(text, 0).ends, ENDS)

    def test_a_fault_is_read_with_its_line(self):
        line = "fault: game 25: T 5: the engine's turn (a turn) is illegal: no such move"
        outcome = check_selfplay.outcome_of(self.NOT_MET % (29, 10, 0, 1) + line + "\n", 1)
        self.assertEqual(outcome.faults, (line,))
        self.assertEqual(outcome.ends, check_selfplay.Ends(29, 10, ()))

    def test_a_fault_counted_with_no_line_is_still_a_fault(self):
        outcome = check_selfplay.outcome_of(self.NOT_MET % (29, 10, 0, 1), 1)
        self.assertEqual(len(outcome.faults), 1)
        self.assertIn("1 counted in the nm16 line", outcome.faults[0])

    def test_a_fault_count_with_fewer_lines_than_it_counts_is_a_fault_and_no_error(self):
        line = "fault: game 25: T 5: the engine's turn (a turn) is illegal: no such move"
        outcome = check_selfplay.outcome_of(self.NOT_MET % (27, 10, 0, 3) + line + "\n", 1)
        self.assertEqual(outcome.faults, (line, "3 counted in the nm16 line, with 1 `fault: game` lines"))
        self.assertEqual(outcome.ends, check_selfplay.Ends(27, 10, ()))

    def test_a_fault_line_the_nm16_line_does_not_count_is_still_a_fault(self):
        # The tool prints a `fault: game` line for a game that holds a fault text, whatever its end.
        outcome = check_selfplay.outcome_of(self.NOT_MET % (30, 10, 0, 0) + "fault: game 50: beside another end\n", 1)
        self.assertEqual(outcome.faults, ("fault: game 50: beside another end",))

    def test_one_nm16_line_exactly(self):
        for text, count in (("complete 40 games\n", 0), (MET_LINE + MET_LINE, 2)):
            with self.subTest(count=count), self.assertRaisesRegex(check_selfplay.SelfplayError, f"{count} nm16 lines, not 1"):
                check_selfplay.outcome_of(text, 0)

    def test_the_nm16_line_counts_forty_games_played(self):
        text = MET_LINE.replace("40 of 1000", "39 of 1000").replace("30 verdicts", "29 verdicts")
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "counts 39 games played, not 40"):
            check_selfplay.outcome_of(text, 0)

    def test_the_nm16_lines_ends_are_as_many_as_its_games(self):
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "counts 39 ends for 40 games"):
            check_selfplay.outcome_of(MET_LINE.replace("30 verdicts", "29 verdicts"), 0)

    def test_the_undecided_lines_are_as_many_as_the_nm16_line_counts(self):
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "0 `undecided: game` lines, where its nm16 line counts 1"):
            check_selfplay.outcome_of(self.NOT_MET % (29, 10, 1, 0), 1)
        text = self.NOT_MET % (29, 10, 1, 0) + "undecided: game 325 (x)\nundecided: game 600 (y)\n"
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "2 `undecided: game` lines, where its nm16 line counts 1"):
            check_selfplay.outcome_of(text, 1)
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "1 `undecided: game` lines, where its nm16 line counts 0"):
            check_selfplay.outcome_of(MET_LINE + "undecided: game 600 (y)\n", 0)

    def test_the_last_words_agree_with_the_lines(self):
        undecided = self.NOT_MET % (29, 10, 1, 0) + "undecided: game 600 (y)\n"
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "ends 'every game played ended in a verdict or at the cap'"):
            check_selfplay.outcome_of(undecided.replace("NOT MET", check_selfplay.NM16_MET), 1)
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "ends 'NOT MET', and its lines count 0 undecided and 0 with"):
            check_selfplay.outcome_of(MET_LINE.replace(check_selfplay.NM16_MET, "NOT MET"), 1)
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "neither"):
            check_selfplay.outcome_of(MET_LINE.replace(check_selfplay.NM16_MET, "met"), 0)

    def test_the_exit_status_agrees_with_the_lines(self):
        undecided = self.NOT_MET % (29, 10, 1, 0) + "undecided: game 600 (y)\n"
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "the run exited 0, and its lines count 1 undecided"):
            check_selfplay.outcome_of(undecided, 0)
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "the run exited 1, and its lines count 0 undecided and 0 with"):
            check_selfplay.outcome_of(MET_LINE, 1)
        fault = self.NOT_MET % (29, 10, 0, 1) + "fault: game 25: x\n"
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "the run exited 0, and its lines count 0 undecided and 1 with"):
            check_selfplay.outcome_of(fault, 0)

    def test_the_undecided_games_are_the_slices_in_order(self):
        text = self.NOT_MET % (28, 10, 2, 0) + "undecided: game 600 (y)\nundecided: game 325 (x)\n"
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "not in ascending order"):
            check_selfplay.outcome_of(text, 1)
        text = self.NOT_MET % (29, 10, 1, 0) + "undecided: game 601 (y)\n"
        with self.assertRaisesRegex(check_selfplay.SelfplayError, "game 601 is not one of the slice's"):
            check_selfplay.outcome_of(text, 1)


class CheckEndsTests(Base):
    """A run held to the ends its pin names: an undecided game the pin names passes and says NM16 NOT MET."""

    def test_a_named_undecided_game_passes_and_the_line_says_not_met(self):
        self.recorded(ends=ENDS_600)
        with self.mode("undecided", short="honest"):
            status, message = self.check()
        self.assertEqual(status, 0, message)
        self.assertEqual(message, "check_selfplay: the slice checksum is 42, as pinned (selfplay-slice.txt); NM16 NOT MET: "
                                  "game 600 of the slice ended undecided, as pinned")

    def test_two_named_undecided_games_pass_and_both_are_in_the_line(self):
        self.recorded(ends=ENDS_325_600)
        with self.mode("undecided:325,600", short="honest"):
            status, message = self.check()
        self.assertEqual(status, 0, message)
        self.assertTrue(message.endswith("; NM16 NOT MET: games 325 and 600 of the slice ended undecided, as pinned"), message)

    def test_a_pin_that_names_no_game_says_nothing_of_nm16(self):
        self.recorded()
        with self.mode("honest"):
            for short in (False, True):
                status, message = self.check(short=short)
                self.assertEqual(status, 0, message)
                self.assertNotIn("NM16", message)

    def test_a_named_game_that_ends_decided_fails(self):
        self.recorded(ends=ENDS_600)
        with self.mode("honest"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("the slice against selfplay-slice.txt: the pin names game 600 as undecided, and the run's did not end "
                      "so", message)
        self.assertIn("its games ended 30 verdicts, 10 at the cap, 0 undecided, and the pin holds 29 verdicts, 10 at the cap, "
                      "1 undecided", message)

    def test_another_undecided_game_than_the_named_one_fails_on_both(self):
        # As many undecided as the pin counts, and another game: the counts agree and the games do not.
        self.recorded(ends=ENDS_600)
        with self.mode("undecided:325"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("game 325 ended undecided, and the pin does not name it", message)
        self.assertIn("the pin names game 600 as undecided, and the run's did not end so", message)
        self.assertNotIn("its games ended", message)

    def test_one_undecided_game_more_or_fewer_than_named_fails(self):
        self.recorded(ends=ENDS_600)
        with self.mode("undecided:325,600"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("game 325 ended undecided, and the pin does not name it", message)
        self.assertNotIn("the pin names game", message)
        self.recorded(ends=ENDS_325_600)
        with self.mode("undecided:600"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("the pin names game 325 as undecided, and the run's did not end so", message)
        self.assertNotIn("does not name", message)
        self.recorded(ends=check_selfplay.Ends(27, 10, (25, 325, 600)))
        with self.mode("undecided:600"):
            status, message = self.check()
        self.assertIn("the pin names games 25 and 325 as undecided", message)
        self.recorded()
        with self.mode("undecided:325,600"):
            status, message = self.check()
        self.assertIn("games 325 and 600 ended undecided, and the pin does not name them", message)

    def test_the_counts_are_held_beside_the_games(self):
        # The pinned games, and a verdict where the pin holds a game at the cap.
        self.recorded(ends=check_selfplay.Ends(28, 11, (600,)))
        with self.mode("undecided"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("its games ended 29 verdicts, 10 at the cap, 1 undecided, and the pin holds 28 verdicts, 11 at the cap, "
                      "1 undecided", message)
        self.assertNotIn("does not name", message)

    def test_a_fault_fails_whatever_the_pin_holds(self):
        for ends, mode in ((ENDS, "fault"), (ENDS_600, "undecided+fault"), (ENDS, "faultline"), (ENDS_600, "fault")):
            with self.subTest(mode=mode, ends=ends):
                self.recorded(ends=ends)
                with self.mode(mode):
                    status, message = self.check()
                self.assertEqual(status, 1)
                self.assertIn("a game of the slice had a fault, and a fault never passes: fault: game", message)
                self.assertNotIn("as pinned", message)

    def test_a_fault_fails_with_every_other_line_as_pinned(self):
        # A fault beside another end: the checksum, the settings, the counts and the games are the pin's.
        for pinned, mode in ((ENDS, "faultline"), (ENDS_600, "undecided+faultline")):
            with self.subTest(mode=mode):
                self.recorded(ends=pinned)
                with self.mode(mode):
                    status, message = self.check()
                self.assertEqual(status, 1, message)
                ours = [l for l in message.splitlines() if l.startswith("check_selfplay: the slice against ")]
                self.assertEqual(ours, ["check_selfplay: the slice against selfplay-slice.txt: a game of the slice had a "
                                        "fault, and a fault never passes: fault: game 50: a fault beside another end"])
                self.assertIn("a fault is mended, never recorded.", message)

    def test_no_pin_can_hold_a_faulted_games_counts(self):
        # A game that ends in a fault is in none of the three counts, so they add to 39, and 39 is not a pin's.
        self.recorded()
        self.pin.write_text(self.pin.read_text(encoding="utf-8").replace("ends 30 verdicts", "ends 29 verdicts"), encoding="utf-8")
        with self.mode("fault"), self.assertRaisesRegex(check_selfplay.SelfplayError, "counts 39 games, not 40"):
            self.check()

    def test_a_fault_count_with_fewer_lines_fails_as_a_fault(self):
        self.recorded()
        with self.mode("fault+faultcount:3+verdicts:27"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("a fault never passes: fault: game 25: ", message)
        self.assertIn("3 counted in the nm16 line, with 1 `fault: game` lines", message)

    def test_an_undecided_game_the_pin_does_not_name_is_reported_beside_a_fault(self):
        self.recorded()
        with self.mode("undecided+fault"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("a game of the slice had a fault, and a fault never passes: fault: game 25", message)
        self.assertIn("game 600 ended undecided, and the pin does not name it", message)
        self.assertIn("check_selfplay: NM16 NOT MET: game 600 of the slice ended undecided in this run", message)

    def test_a_failing_slice_check_says_not_met_while_its_pin_names_a_game(self):
        # The named game now ends decided, so the tool's own last words are that the clause is met.
        self.recorded(ends=ENDS_600)
        with self.mode("honest"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("every game played ended in a verdict or at the cap", message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided\n", message)
        # The named game ends undecided as pinned and the checksum moved.
        with self.mode("undecided+moved"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("the slice checksum is 43, the pin 42", message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided\n", message)
        # A fault, too.
        with self.mode("undecided+fault"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided\n", message)
        # The slice's check names the games of the slice's pin, and not the short pin's beside them.
        self.recorded(ends=ENDS_600, short_ends=ENDS_600)
        with self.mode("undecided+moved"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided\n", message)

    def test_a_failing_short_check_says_not_met_while_either_pin_names_a_game(self):
        # The short run is clean but its checksum moved: the tool's own last words are that the clause is met.
        self.recorded(ends=ENDS_600)
        with self.mode("undecided", short="moved"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1, message)
        self.assertIn("the slice checksum is 25, the pin 24", message)
        self.assertIn("every game played ended in a verdict or at the cap", message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided\n", message)
        self.recorded(ends=ENDS_325_600, short_ends=ENDS_600)
        with self.mode("undecided:325,600", short="undecided+moved"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1, message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice-short.txt names game 600 of the short run as undecided; "
                      "selfplay-slice.txt names games 325 and 600 of the slice as undecided\n", message)

    def test_a_failing_check_names_the_pinned_games_and_the_runs_new_ones(self):
        self.recorded(ends=ENDS_600)
        with self.mode("undecided:325,600"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided; game "
                      "325 of the slice ended undecided in this run\n", message)
        self.recorded()
        with self.mode("honest", short="undecided:325,600"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1, message)
        self.assertIn("\ncheck_selfplay: NM16 NOT MET: games 325 and 600 of the short run ended undecided in this run\n",
                      message)

    def test_a_failing_check_says_nothing_of_not_met_while_no_pin_names_a_game_and_none_ended_so(self):
        self.recorded()
        with self.mode("moved"):
            for short in (False, True):
                status, message = self.check(short=short)
                self.assertEqual(status, 1, message)
                self.assertNotIn("NOT MET", message)
        # The slice check reads the slice's pin for it, not the short pin: a pair that disagrees is its own problem.
        with self.mode("fault"):
            status, message = self.check()
        self.assertEqual(status, 1, message)
        self.assertNotIn("check_selfplay: NM16 NOT MET", message)

    def test_main_prints_not_met_for_a_failing_check(self):
        # The slice ends its named game decided, and the short run's checksum moved: each check fails.
        self.recorded(ends=ENDS_600)
        with self.mode("honest", short="moved"):
            status, out = self.main()
            self.assertEqual(status, 1, out)
            self.assertIn("check_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided", out)
            status, out = self.main("--short")
        self.assertEqual(status, 1, out)
        self.assertIn("check_selfplay: NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided", out)

    def test_a_run_whose_closing_lines_do_not_agree_is_an_error_naming_the_run(self):
        modes = ("undecided+exit:0", "exit:1", "nonm16", "twonm16", "undecided+count:0", "count:1", "played:39",
                 "verdicts:5", "undecided+words:met", "words:notmet", "words:met in part", "undecided:601",
                 "undecided:325,600+unordered", "fault+exit:0")
        for pinned in (ENDS, ENDS_600):
            self.recorded(ends=pinned, short_ends=pinned)
            for mode in modes:
                for short, name in ((False, "the slice"), (True, "the short run")):
                    with self.subTest(mode=mode, short=short, pinned=pinned), self.mode(mode):
                        with self.assertRaisesRegex(check_selfplay.SelfplayError, f"^{name} \\(held to "):
                            self.check(short=short)

    def test_the_short_check_says_not_met_for_a_game_the_slices_pin_names(self):
        self.recorded(ends=ENDS_600)
        with self.mode("undecided", short="honest"):
            status, message = self.check(short=True)
        self.assertEqual(status, 0, message)
        self.assertEqual(message, "check_selfplay: the short run's slice checksum is 24, as pinned (selfplay-slice-short.txt, "
                                  "beside the slice's 42 in selfplay-slice.txt); NM16 NOT MET: selfplay-slice.txt names game "
                                  "600 of the slice as undecided")

    def test_the_short_check_names_its_own_undecided_games_first(self):
        self.recorded(ends=ENDS_325_600, short_ends=ENDS_600)
        with self.mode("undecided:325,600", short="undecided"):
            status, message = self.check(short=True)
        self.assertEqual(status, 0, message)
        self.assertTrue(message.endswith("; NM16 NOT MET: game 600 of the short run ended undecided, as pinned; "
                                         "selfplay-slice.txt names games 325 and 600 of the slice as undecided"), message)

    def test_the_short_run_is_held_to_the_short_pins_ends_not_the_slices(self):
        # The slice's pin names game 600 and the short pin none: a short run that ends it undecided fails.
        self.recorded(ends=ENDS_600)
        with self.mode("undecided"):
            status, message = self.check(short=True)
        self.assertEqual(status, 1)
        self.assertIn("the short run against selfplay-slice-short.txt: game 600 ended undecided, and the pin does not name "
                      "it", message)
        # And the other way round: the short pin names it, the slice's does not, and the slice ends it undecided.
        self.recorded(short_ends=ENDS_600)
        with self.mode("undecided"):
            status, message = self.check()
        self.assertEqual(status, 1)
        self.assertIn("the slice against selfplay-slice.txt: game 600 ended undecided, and the pin does not name it", message)

    def test_main_exits_0_and_prints_not_met_for_a_named_game(self):
        self.recorded(ends=ENDS_600)
        with self.mode("undecided", short="honest"):
            status, out = self.main()
            self.assertEqual(status, 0, out)
            self.assertIn("NM16 NOT MET: game 600 of the slice ended undecided, as pinned", out)
            status, out = self.main("--short")
            self.assertEqual(status, 0, out)
            self.assertIn("NM16 NOT MET: selfplay-slice.txt names game 600 of the slice as undecided", out)
        with self.mode("undecided+fault", short="honest"):
            status, out = self.main()
        self.assertEqual(status, 1, out)
        with self.mode("undecided+exit:0", short="honest"):
            status, out = self.main()
        self.assertEqual(status, 2, out)


class RecordEndsTests(Base):
    """The recording: an undecided game is recorded by number, a fault never."""

    def test_an_undecided_game_of_the_slice_is_recorded_by_number(self):
        with self.mode("undecided", short="honest"):
            status, message = self.record()
            self.assertEqual(status, 0, message)
            self.assertEqual(check_selfplay.read_pin(self.pin), (42, SETTINGS, ENDS_600))
            self.assertEqual(check_selfplay.read_short_pin(self.short_pin), (24, SHORT_SETTINGS, ENDS, 42))
            self.assertEqual(message.splitlines()[-1], "check_selfplay: NM16 NOT MET: recorded as undecided, by number: game "
                                                       "600 of the slice. The gate report says why each is recorded.")
            self.assertEqual(self.check()[0], 0)
            self.assertEqual(self.check(short=True)[0], 0)
        with self.mode("honest"):
            self.assertEqual(self.check()[0], 1)

    def test_an_undecided_game_of_both_runs_is_recorded_in_both_pins(self):
        with self.mode("undecided:325,600", short="undecided:325"):
            status, message = self.record()
        self.assertEqual(status, 0, message)
        self.assertEqual(check_selfplay.read_pin(self.pin)[2], ENDS_325_600)
        self.assertEqual(check_selfplay.read_short_pin(self.short_pin)[2], check_selfplay.Ends(29, 10, (325,)))
        self.assertIn("recorded as undecided, by number: games 325 and 600 of the slice; game 325 of the short run.", message)

    def test_a_recording_with_every_game_decided_says_nothing_of_nm16(self):
        with self.mode("honest"):
            status, message = self.record()
        self.assertEqual(status, 0, message)
        self.assertNotIn("NM16", message)
        self.assertEqual(len(message.splitlines()), 2)

    def test_a_game_undecided_in_the_short_run_alone_is_not_recorded(self):
        # Each record of the short run is the opening part of the slice's: such a pair is not one tool's two runs.
        for slice_mode, short_mode in (("honest", "undecided"), ("undecided", "undecided:325"), ("undecided", "undecided:325,600")):
            with self.subTest(slice=slice_mode, short=short_mode), self.mode(slice_mode, short=short_mode):
                with self.assertRaisesRegex(check_selfplay.SelfplayError, "ended undecided in the short run and not in the "
                                                                          "slice.*neither pin recorded"):
                    self.record()
            self.assertFalse(self.pin.exists())
            self.assertFalse(self.short_pin.exists())

    def test_a_fault_is_never_recorded_beside_an_undecided_game(self):
        for slice_mode, short_mode in (("undecided+fault", "honest"), ("undecided", "fault"), ("faultline", "honest"),
                                       ("undecided", "faultline")):
            with self.subTest(slice=slice_mode, short=short_mode), self.mode(slice_mode, short=short_mode):
                status, message = self.record()
                self.assertEqual(status, 1)
                self.assertIn("a fault is never recorded", message)
                self.assertFalse(self.pin.exists())
                self.assertFalse(self.short_pin.exists())

    def test_a_faulted_run_that_prints_no_checksum_is_refused_for_its_fault(self):
        # The fault is what the recording reports, whatever else the run left out.
        for slice_mode, short_mode in (("fault+noslice", "honest"), ("honest", "fault+noslice")):
            with self.subTest(slice=slice_mode, short=short_mode), self.mode(slice_mode, short=short_mode):
                status, message = self.record()
                self.assertEqual(status, 1)
                self.assertIn("a fault is never recorded", message)
                self.assertFalse(self.pin.exists())
                self.assertFalse(self.short_pin.exists())

    def test_a_run_whose_closing_lines_do_not_agree_is_not_recorded(self):
        for mode in ("undecided+exit:0", "exit:1", "nonm16", "twonm16", "undecided+count:0", "played:39", "undecided:601"):
            for slice_mode, short_mode, name in ((mode, "honest", "the slice"), ("honest", mode, "the short run")):
                with self.subTest(slice=slice_mode, short=short_mode), self.mode(slice_mode, short=short_mode):
                    with self.assertRaisesRegex(check_selfplay.SelfplayError, f"^{name} .*neither pin recorded"):
                        self.record()
                    self.assertFalse(self.pin.exists())
                    self.assertFalse(self.short_pin.exists())

    def test_main_records_an_undecided_game_and_then_checks_it(self):
        with self.mode("undecided", short="honest"):
            status, out = self.main("--record")
            self.assertEqual(status, 0, out)
            self.assertIn("NM16 NOT MET: recorded as undecided, by number: game 600 of the slice", out)
            self.assertIn("undecided 600\n", self.pin.read_text(encoding="utf-8"))
            self.assertNotIn("undecided", "".join(l for l in self.short_pin.read_text(encoding="utf-8").splitlines(True)
                                                  if not l.startswith("#") and not l.startswith("ends ")))
            self.assertEqual(self.main()[0], 0)
            self.assertEqual(self.main("--short")[0], 0)
        with self.mode("undecided:325,600", short="honest"):
            status, out = self.main()
            self.assertEqual(status, 1, out)
            self.assertIn("game 325 ended undecided, and the pin does not name it", out)


if __name__ == "__main__":
    unittest.main()

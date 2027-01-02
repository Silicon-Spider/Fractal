"""tools/check_tls.py against a program that g++ 16.2 for Windows compiles wrongly, and against the same one put right.

A program finds its own fault: it prints 15 where the thread's variable was written, 0 where the program's own copy was. So
the test holds under any compiler: the check must find something just where the program goes wrong.

    python tools/tests/test_check_tls.py        (Windows, with g++ and objdump on the PATH; skipped elsewhere)
"""
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECK = ROOT / "tools" / "check_tls.py"

VARIABLE = "constinit thread_local unsigned short walk[8]{};"
# A loop that reaches the elements of another unit's thread_local by its counter.
PROGRAM = """
extern "C" int printf(const char*, ...);
extern constinit thread_local unsigned short walk[8];
int grown(int);
__attribute__((noinline)) void fill(int n) {
  unsigned short* to = walk;
  HIDE
  for (long long i = 0; i < 3; ++i) {
    const unsigned short had = to[i + 1];
    const int got = grown(n + static_cast<int>(i));
    if (had < got) to[i + 1] = static_cast<unsigned short>(got);
  }
}
__attribute__((noinline)) int grown(int x) { __asm__ volatile(""); return x; }
__attribute__((noinline)) int total() { return walk[1] + walk[2] + walk[3]; }
int main(int argc, char**) {
  fill(argc + 3);
  printf("%d", total());
}
"""


@unittest.skipUnless(sys.platform == "win32" and shutil.which("g++") and shutil.which("objdump"), "Windows with g++ only")
class CheckTls(unittest.TestCase):
    def build(self, folder: Path, hide: str, *flags: str, program: str = PROGRAM) -> tuple[bool, int, str]:
        """Whether the program is right, the check's exit status, and what it printed."""
        (folder / "a.cpp").write_text(VARIABLE)
        (folder / "b.cpp").write_text(program.replace("HIDE", hide))
        exe = folder / "t.exe"
        subprocess.run(["g++", "-std=c++20", *flags, str(folder / "a.cpp"), str(folder / "b.cpp"), "-o", str(exe)], check=True)
        printed = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn(printed, ("15", "0"))
        done = subprocess.run([sys.executable, "-I", str(CHECK), str(exe)], capture_output=True, text=True)
        return printed == "15", done.returncode, done.stdout

    def test_it_finds_what_the_program_shows(self) -> None:
        for flags in (["-O1"], ["-O2"], ["-O3"], ["-O2", "-s"]):
            with self.subTest(flags=flags), tempfile.TemporaryDirectory() as folder:
                right, status, text = self.build(Path(folder), "", *flags)
                self.assertEqual(status, 0 if right else 1, text)
                if not right and "-s" not in flags:
                    self.assertIn("walk", text)

    def test_a_hidden_address_is_right(self) -> None:
        # The form src/evaluator.cpp uses (this_threads).
        for flags in (["-O1"], ["-O2"], ["-O3"]):
            with self.subTest(flags=flags), tempfile.TemporaryDirectory() as folder:
                right, status, text = self.build(Path(folder), '__asm__("" : "+r"(to));', *flags)
                self.assertTrue(right)
                self.assertEqual(status, 0, text)

    def test_the_evaluator_hides_its_scan(self) -> None:
        # this_threads as src/evaluator.cpp has it, not a copy of it: without its asm statement this goes wrong again.
        source = (ROOT / "src" / "evaluator.cpp").read_text(encoding="utf-8")
        form = re.search(r"^template <class T>\nT& this_threads\(.*?^}\n", source, re.S | re.M)
        assert form is not None
        self.assertRegex(source, r"static thread_local relscan::Scan (\w+);\n\s*relscan::Scan& scan = this_threads\(\1\);")
        program = PROGRAM.replace("unsigned short* to = walk;", "unsigned short* to = this_threads(walk);")
        for flags in (["-O1"], ["-O2"], ["-O3"]):
            with self.subTest(flags=flags), tempfile.TemporaryDirectory() as folder:
                right, status, text = self.build(Path(folder), "", *flags, program=form[0] + program)
                self.assertTrue(right)
                self.assertEqual(status, 0, text)

    def test_an_address_taken_without_a_stored_pointer(self) -> None:
        # The other way to name the program's own copy: relative to the instruction. Written by hand, for g++ 16.2 takes the
        # stored pointer each time. (A g++ that keeps thread_local variables elsewhere has no such symbol to link.)
        with tempfile.TemporaryDirectory() as folder:
            self.build(Path(folder), "", "-O2")
            if b"__emutls_v.walk" in (Path(folder) / "t.exe").read_bytes():
                self.skipTest("this g++ does not keep thread_local variables in .tls")
            right, status, text = self.build(Path(folder), '__asm__("leaq walk(%%rip), %0" : "=r"(to));', "-O2", "-fno-lto")
            self.assertEqual(status, 0 if right else 1, text)
            if not right:
                self.assertRegex(text, r"fill.*names walk")

    def test_without_relocations_it_does_not_pass(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            right, status, text = self.build(Path(folder), "", "-O2", "-Wl,--disable-dynamicbase,--disable-reloc-section")
            self.assertNotEqual((right, status), (False, 0), text)

    def test_what_is_no_program(self) -> None:
        done = subprocess.run([sys.executable, "-I", str(CHECK), __file__], capture_output=True, text=True)
        self.assertEqual(done.returncode, 2)


if __name__ == "__main__":
    unittest.main()

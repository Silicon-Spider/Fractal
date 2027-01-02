#!/usr/bin/env python3
"""Whether a Windows build reaches every thread_local variable through the running thread.

g++ 16 on Windows keeps thread_local variables in the program's .tls section. The system copies that section for each
thread, and a thread has to use its own copy, found through %gs:0x58. g++ 16.2 of MSYS2 gets one case wrong: a
thread_local defined in another unit, whose elements a loop reaches by its counter. It then takes the variable's address
as if it were an ordinary one, and reads and writes the section itself, which no thread's copy follows. Link-time
optimisation splits a program into units of its own, so there it can happen to a variable that is private to its file.
Nothing warns of it. (The same fault, reported by others: MSYS2, MINGW-packages, issue 34789.)

So this looks at the finished program for anything that names a place inside .tls:
- an instruction that addresses it relative to itself (objdump's disassembly);
- a stored pointer to it (the program's base relocations), other than those of the run-time library's own TLS directory.
A right access does neither: it adds an offset from the section's start to the thread's block.
A program linked without base relocations (-Wl,--disable-reloc-section) doesn't list its stored pointers, and g++ goes through
just such a pointer, so that one counts as unreadable.

Usage: python tools/check_tls.py [--objdump PATH] PROGRAM.exe...
Exit status 0 when nothing is wrong, 1 when something is, 2 when a file can't be read. It needs the objdump of the
compiler's binutils for the instructions' addresses; a program without symbols is checked all the same, but then the
variable is named by its address alone.
"""
from __future__ import annotations

import argparse
import bisect
import re
import struct
import subprocess
import sys
from pathlib import Path

RIP = re.compile(r"^\s*([0-9a-f]+):\s+(.*?)\s+#\s+(?:0x)?([0-9a-f]+)\b")
FUNCTION = re.compile(r"^([0-9a-f]+) <(.*)>:$")
SYMBOL = re.compile(r"^\[\s*\d+\]\(sec\s+(-?\d+)\)\(fl 0x[0-9a-f]+\)\(ty\s+[0-9a-f]+\)\(scl\s+(\d+)\) \(nx \d+\) 0x([0-9a-f]+) (\S+)")


class Unreadable(Exception):
    pass


class Image:
    """The parts of a 64-bit Windows program that the check needs."""

    def __init__(self, path: Path) -> None:
        data = path.read_bytes()
        if data[:2] != b"MZ":
            raise Unreadable("not a Windows program")
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[pe:pe + 4] != b"PE\0\0":
            raise Unreadable("not a Windows program")
        sections, optional = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
        head = pe + 24
        if struct.unpack_from("<H", data, head)[0] != 0x20B:
            raise Unreadable("not a 64-bit program")
        self.base: int = struct.unpack_from("<Q", data, head + 24)[0]
        self.data = data
        self.sections: list[tuple[str, int, int, int]] = []  # name, address from the base, size, place in the file
        for i in range(sections):
            at = head + optional + 40 * i
            size, address, raw, where = struct.unpack_from("<IIII", data, at + 8)
            self.sections.append((data[at:at + 8].rstrip(b"\0").decode("latin-1"), address, max(size, raw), where))
        self.directory = lambda n: struct.unpack_from("<II", data, head + 112 + 8 * n)

    def at(self, address: int) -> int:
        for _, start, size, where in self.sections:
            if start <= address < start + size:
                return where + address - start
        raise Unreadable(f"no section holds {address:#x}")

    def tls(self) -> tuple[int, int] | None:
        for name, start, size, _ in self.sections:
            if name == ".tls":
                return start, start + size
        return None

    def pointers(self) -> list[tuple[int, int]]:
        """(where a pointer is stored, what it points to), both from the base: the 64-bit base relocations."""
        found = []
        at, size = self.directory(5)
        end = at + size
        while at < end:
            page, length = struct.unpack_from("<II", self.data, self.at(at))
            if length < 8:
                break
            for i in range((length - 8) // 2):
                entry = struct.unpack_from("<H", self.data, self.at(at) + 8 + 2 * i)[0]
                if entry >> 12 == 10:
                    where = page + (entry & 0xFFF)
                    found.append((where, struct.unpack_from("<Q", self.data, self.at(where))[0] - self.base))
            at += length
        return found


def check(path: Path, objdump: str) -> list[str]:
    image = Image(path)
    tls = image.tls()
    if tls is None:
        return []
    low, high = tls
    if image.directory(5)[1] == 0:
        raise Unreadable("no base relocations, so a stored pointer to a thread_local can't be found")

    # The names of what lies in .tls, where the program still has them.
    number = 1 + [name for name, *_ in image.sections].index(".tls")
    names: list[tuple[int, str]] = []
    table = subprocess.run([objdump, "-t", str(path)], capture_output=True, text=True, errors="replace")
    for line in table.stdout.splitlines():
        m = SYMBOL.match(line)
        if m and int(m[1]) == number and not m[4].startswith("."):
            names.append((low + int(m[3], 16), m[4]))
    names.sort()

    def name(address: int) -> str:
        i = bisect.bisect_right(names, (address, "\x7f")) - 1
        return names[i][1] if i >= 0 else f"offset {address - low:#x} of .tls"

    wrong = []
    directory, size = image.directory(9)
    for where, to in image.pointers():
        if low <= to < high and not directory <= where < directory + size:
            wrong.append(f"a stored pointer at {image.base + where:#x} to {name(to)}")
    listing = subprocess.Popen([objdump, "-d", "--no-show-raw-insn", str(path)], stdout=subprocess.PIPE, text=True,
                               errors="replace")
    function = "?"
    seen = 0
    assert listing.stdout is not None
    for line in listing.stdout:
        if m := FUNCTION.match(line):
            function = m[2]
            seen += 1
        elif m := RIP.match(line):
            to = int(m[3], 16) - image.base
            if low <= to < high:
                wrong.append(f"{function}: {m[1]}: {m[2]} names {name(to)}")
    if listing.wait() != 0 or seen == 0:
        raise Unreadable(f"{objdump} could not disassemble it")
    return wrong


def main() -> int:
    parser = argparse.ArgumentParser(description=(__doc__ or "").splitlines()[0])
    parser.add_argument("--objdump", default="objdump")
    parser.add_argument("program", nargs="+", type=Path)
    args = parser.parse_args()
    status = 0
    for path in args.program:
        try:
            wrong = check(path, args.objdump)
        except (Unreadable, OSError, struct.error) as why:
            print(f"check_tls: {path}: {why}", file=sys.stderr)
            return 2
        for line in wrong:
            print(f"{path}: {line}")
        print(f"{path}: {len(wrong)} accesses past the running thread's copy" if wrong else f"{path}: right")
        status = max(status, 1 if wrong else 0)
    return status


if __name__ == "__main__":
    sys.exit(main())

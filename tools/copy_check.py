#!/usr/bin/env python3
"""Compare this repository with the engines whose code must never be in it (decision NR8, spec 3.5).

The oracle harness's own copy check covers the engines it pins. This one covers the rest: the
engines named in tools/copy_check.toml, each at a pinned commit, and the parts of Temporal-5D
that Fractal did not copy (spec 3.2). Their sources are fetched into a cache OUTSIDE this
repository and are read by this tool only: it never prints a line of them, only where a match
is - so that neither a person nor an agent reads another engine's code by running it.

A match is reported when code in this repository equals a source's in one of three ways:
  lines   six consecutive lines of logic, compared without comments or spacing;
  line    one long line of logic, likewise;
  tokens  a run of sixty tokens with every identifier ignored, so that a paste with the names
          changed is still found. A run that only repeats one short pattern (a list of fields,
          of calls, of comparisons) says nothing with its names gone, and is left out.
An exact match (lines, line) is reported whoever else holds the same text: one engine often
carries another's code, and a paste of it is still a paste. It is reported against the first
source that holds it, with the other engines named. A run of tokens that two or more engines
share is idiom or boilerplate as often as not, and is counted and not reported; several pinned
commits of one engine count as that one engine. For a file copied from Temporal-5D, only what
Fractal changed in it is held against Temporal-5D's uncopied parts: the rest of the file is
Temporal-5D's own text.

A match is settled by rewriting the code from the idea, or - where it is a coincidence - by a
waiver in tools/copy_check.toml that says why. A waiver that excuses nothing fails the run.

Usage:
  python tools/copy_check.py                 fetch what the cache lacks, then check the whole tree
  python tools/copy_check.py --offline       never fetch: fail on a source the cache lacks
  python tools/copy_check.py --cache DIR     the cache (default: FRACTAL_COPY_CHECK_CACHE, else
                                             the user's cache directory); never inside the repository
  python tools/copy_check.py --json FILE     also write the report as JSON
Exit status 0 when nothing unwaived matches and every source was read, 1 otherwise.

Standard library and git only. The oracle harness is on the other side of the boundary and is
left out: this tool reads nothing under it, and the harness's own copy check covers its side.
"""
from __future__ import annotations

import argparse
import difflib
import hashlib
import json
import os
import re
import subprocess
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = Path(__file__).resolve().with_suffix(".toml")

C_LIKE = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp", ".js", ".mjs", ".ts", ".rs", ".zig", ".cu", ".cuh"}
PYTHON = {".py", ".pyx"}

C_KEYWORDS = frozenset("""
alignas alignof and auto bool break case catch char class const constexpr const_cast continue decltype default
delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline int long
mutable namespace new noexcept not nullptr operator or private protected public register reinterpret_cast return
short signed sizeof static static_assert static_cast struct switch template this thread_local throw true try
typedef typeid typename union unsigned using virtual void volatile while define include ifdef ifndef endif pragma
elif undef function var let async await fn impl pub mut match use mod trait
""".split())
PY_KEYWORDS = frozenset("""
False None True and as assert async await break class continue def del elif else except finally for from global
if import in is lambda nonlocal not or pass raise return try while with yield
""".split())

C_TOKEN = re.compile(r"""
    (?P<comment>//[^\n]*|/\*.*?\*/)
  | (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
  | (?P<number>\.?\d(?:[eEpP][+-]|[\w.'])*)
  | (?P<word>[A-Za-z_]\w*)
  | (?P<newline>\n)
  | (?P<space>[ \t\r\f\v]+)
  | (?P<other>.)
""", re.S | re.X)
PY_TOKEN = re.compile(r"""
    (?P<comment>\#[^\n]*)
  | (?P<string>\"\"\".*?\"\"\"|'''.*?'''|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
  | (?P<number>\.?\d(?:[eE][+-]|[\w.])*)
  | (?P<word>[A-Za-z_]\w*)
  | (?P<newline>\n)
  | (?P<space>[ \t\r\f\v]+)
  | (?P<other>.)
""", re.S | re.X)
NOT_LOGIC = re.compile(r"^(# ?(include|pragma|ifndef|ifdef|endif|define \w+$)|import |from \S+ import |using |namespace |package )")


@dataclass(frozen=True)
class Limits:
    lines: int = 6       # consecutive lines of logic
    long_line: int = 100  # one line of logic this long, spaces between tokens not counted
    tokens: int = 60     # a run of tokens, identifiers ignored
    line_width: int = 12  # a line shorter than this is not logic
    distinct: int = 40   # a run of tokens with fewer different four-token sequences than this only repeats itself


@dataclass
class Lexed:
    """One file, as the comparison reads it."""
    tokens: list[str]            # each token with identifiers replaced by one placeholder
    token_line: list[int]        # the line of each token (1-based)
    logic: list[str]             # each line of logic: its tokens, names kept, one space apart
    logic_line: list[int]        # the line of each


def language(path: str) -> str | None:
    suffix = Path(path).suffix.lower()
    return "c" if suffix in C_LIKE else "py" if suffix in PYTHON else None


def lex(text: str, lang: str, limits: Limits = Limits()) -> Lexed:
    pattern, keywords = (C_TOKEN, C_KEYWORDS) if lang == "c" else (PY_TOKEN, PY_KEYWORDS)
    tokens: list[str] = []
    token_line: list[int] = []
    by_line: dict[int, list[str]] = {}
    line = 1
    for found in pattern.finditer(text):
        kind = found.lastgroup
        piece = found.group()
        if kind == "newline":
            line += 1
        elif kind == "comment":
            line += piece.count("\n")
        elif kind == "space":
            pass
        else:
            tokens.append("\x00" if kind == "word" and piece not in keywords else piece)
            token_line.append(line)
            by_line.setdefault(line, []).append(piece)
            line += piece.count("\n")  # a string over several lines
    logic: list[str] = []
    logic_line: list[int] = []
    for number in sorted(by_line):
        pieces = by_line[number]
        joined = " ".join(pieces)
        if (sum(len(p) for p in pieces) >= limits.line_width and any(p[0].isalpha() or p[0] == "_" for p in pieces)
                and not NOT_LOGIC.match(joined)):
            logic.append(joined)
            logic_line.append(number)
    return Lexed(tokens, token_line, logic, logic_line)


def digest(parts: list[str]) -> bytes:
    return hashlib.blake2b("\x01".join(parts).encode("utf-8", "replace"), digest_size=8).digest()


def keys(lexed: Lexed, limits: Limits, mine: bool = False) -> dict[str, list[tuple[bytes, int, int, int]]]:
    """Every comparable piece of a file, by kind: (its hash, where it starts in its list, first line, last line).

    mine: the file is this repository's, and a run of tokens that only repeats itself is left out
    (a source's runs need no such test: one that matches nothing of ours is never looked at).
    """
    found: dict[str, list[tuple[bytes, int, int, int]]] = {"lines": [], "line": [], "tokens": []}
    n = limits.lines
    for i in range(len(lexed.logic) - n + 1):
        found["lines"].append((digest(lexed.logic[i:i + n]), i, lexed.logic_line[i], lexed.logic_line[i + n - 1]))
    for i, text in enumerate(lexed.logic):
        if len(text) - text.count(" ") >= limits.long_line:
            found["line"].append((digest([text]), i, lexed.logic_line[i], lexed.logic_line[i]))
    k = limits.tokens
    tokens = lexed.tokens
    fours = list(zip(tokens, tokens[1:], tokens[2:], tokens[3:])) if mine else []
    for i in range(len(tokens) - k + 1):
        if mine and len(set(fours[i:i + k - 3])) < limits.distinct:
            continue
        found["tokens"].append((digest(tokens[i:i + k]), i, lexed.token_line[i], lexed.token_line[i + k - 1]))
    return found


@dataclass
class Finding:
    kind: str
    path: str
    first: int
    last: int
    source: str
    source_path: str
    source_first: int
    source_last: int
    size: int                       # lines of logic, or tokens: of the longest run, where several were merged
    pieces: int = 1                 # the runs merged into this finding
    also: tuple[str, ...] = ()      # the other engines that hold the same text (exact matches only)
    waived: str = ""                # the waiver's reason, where one excuses it

    def identity(self, text_lines: list[str]) -> str:
        """What a waiver names: the kind, the file and the SHA-256 of the matched lines as they stand."""
        body = "\n".join(line.strip() for line in text_lines[self.first - 1:self.last])
        return hashlib.sha256(f"{self.kind}\n{self.path}\n{body}".encode("utf-8", "replace")).hexdigest()

    def shown(self) -> str:
        unit = "tokens, names ignored" if self.kind == "tokens" else "lines of logic" if self.kind == "lines" else "long line"
        more = f", the longest of {self.pieces} runs" if self.pieces > 1 else ""
        also = f"; also in {', '.join(self.also)}" if self.also else ""
        return (f"{self.path}:{self.first}-{self.last} matches {self.source} {self.source_path}:{self.source_first}-"
                f"{self.source_last} ({self.size} {unit}{more}{also})")


@dataclass
class Report:
    findings: list[Finding] = field(default_factory=list)
    common: int = 0                 # runs of tokens that two or more engines share with the tree: not reported
    own_text: int = 0               # matches inside copied text Fractal did not change: Temporal-5D's own
    files: int = 0
    source_files: dict[str, int] = field(default_factory=dict)


def compare(tree: dict[str, str], sources: dict[str, dict[str, str]], limits: Limits = Limits(),
            unchanged: dict[str, dict[str, set[int]]] | None = None, engines: dict[str, str] | None = None) -> Report:
    """Compare the tree's files with each source's.

    tree and each source map a path to its text. unchanged[source][path] is the set of lines of a
    tree file that are the source's own text by right (a file copied from it, where Fractal has not
    changed the line): a match made mostly of such lines is not a finding. engines[source] names
    the engine a source is a commit of, where several sources are commits of one engine: what they
    share is that engine's, and is reported against the first of them.
    """
    report = Report()
    unchanged = unchanged or {}
    engines = engines or {}
    lexed_tree: dict[str, Lexed] = {}
    wanted: dict[str, dict[bytes, list[tuple[str, int, int, int]]]] = {"lines": {}, "line": {}, "tokens": {}}
    for path, text in sorted(tree.items()):
        lang = language(path)
        if lang is None:
            continue
        report.files += 1
        lexed_tree[path] = lexed = lex(text, lang, limits)
        for kind, pieces in keys(lexed, limits, mine=True).items():
            for key, index, first, last in pieces:
                wanted[kind].setdefault(key, []).append((path, index, first, last))
    # Which source holds each piece the tree has, and where (the first place in each source).
    held: dict[str, dict[bytes, dict[str, tuple[str, int, int]]]] = {"lines": {}, "line": {}, "tokens": {}}
    for name, files in sources.items():
        report.source_files[name] = 0
        for path, text in sorted(files.items()):
            lang = language(path)
            if lang is None:
                continue
            report.source_files[name] += 1
            for kind, pieces in keys(lex(text, lang, limits), limits).items():
                want = wanted[kind]
                for key, _, first, last in pieces:
                    if key in want:
                        held[kind].setdefault(key, {}).setdefault(name, (path, first, last))
    # Runs: consecutive pieces of one tree file that one source holds, and no other source does.
    span = {"lines": limits.lines, "line": 1, "tokens": limits.tokens}
    for kind in ("lines", "line", "tokens"):
        hits: dict[tuple[str, str], list[tuple[int, int, int, tuple[str, int, int]]]] = {}
        shared: dict[tuple[str, str], set[str]] = {}
        for key, places in held[kind].items():
            name = next(n for n in sources if n in places)
            others = {engines.get(n, n) for n in places} - {engines.get(name, name)}
            if others and kind == "tokens":
                report.common += len(wanted[kind][key])
                continue
            where = places[name]
            for path, index, first, last in wanted[kind][key]:
                hits.setdefault((path, name), []).append((index, first, last, where))
                shared.setdefault((path, name), set()).update(others)
        for (path, name), found in sorted(hits.items()):
            found.sort()
            run = [found[0]]
            for hit in found[1:] + [None]:
                if hit is not None and hit[0] == run[-1][0] + 1:
                    run.append(hit)
                    continue
                first, last = run[0][1], run[-1][2]
                size = len(run) + span[kind] - 1
                lexed = lexed_tree[path]
                own = unchanged.get(name, {}).get(path)
                if own is not None:
                    if kind == "tokens":
                        start = run[0][0]
                        lines_of = lexed.token_line[start:start + size]
                    else:
                        start = run[0][0]
                        lines_of = lexed.logic_line[start:start + size]
                    changed = sum(1 for number in lines_of if number not in own)
                    if changed * 2 < len(lines_of):
                        report.own_text += 1
                        run = [hit] if hit is not None else []
                        continue
                report.findings.append(Finding(kind, path, first, last, name, run[0][3][0], run[0][3][1], run[-1][3][2], size,
                                               also=tuple(sorted(shared.get((path, name), ())))))
                run = [hit] if hit is not None else []
    # Matches of one kind with one source that overlap or touch in a file are one finding.
    report.findings.sort(key=lambda f: (f.kind, f.path, f.source, f.first, f.last))
    merged: list[Finding] = []
    for finding in report.findings:
        last = merged[-1] if merged else None
        if (last is not None and (last.kind, last.path, last.source) == (finding.kind, finding.path, finding.source)
                and finding.first <= last.last + 1):
            last.last = max(last.last, finding.last)
            last.size = max(last.size, finding.size)
            last.pieces += finding.pieces
            last.also = tuple(sorted(set(last.also) | set(finding.also)))
        else:
            merged.append(finding)
    report.findings = sorted(merged, key=lambda f: (f.path, f.first, f.kind, f.source))
    return report


# ---- the repository and the cache --------------------------------------------------------------------


def git(*args: str, cwd: Path | None = None, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace",
                          check=check)


def tree_files(root: Path) -> tuple[dict[str, str], list[str]]:
    """Every file git tracks or would track, gitlinks left out, that is in a language the check reads,
    and the top-level directories left out.

    The oracle harness's directory is left out whole: nothing outside it reads it (the boundary).
    It is known by what it holds, never by name: the top-level directory with the git submodules
    in it, which are the pinned oracles.
    """
    staged = git("ls-files", "-s", "-z", cwd=root).stdout.split("\0")
    others = git("ls-files", "--others", "--exclude-standard", "-z", cwd=root).stdout.split("\0")
    paths = [entry.partition("\t")[2] for entry in staged if entry and not entry.startswith("160000")]
    paths += [path for path in others if path and not path.endswith("/")]
    fenced = {entry.partition("\t")[2].split("/", 1)[0] for entry in staged if entry.startswith("160000")}
    found = {}
    for path in sorted(set(paths)):
        if language(path) is None or path.split("/", 1)[0] in fenced:
            continue
        try:
            found[path] = (root / path).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
    return found, sorted(fenced)


def default_cache() -> Path:
    if os.environ.get("FRACTAL_COPY_CHECK_CACHE"):
        return Path(os.environ["FRACTAL_COPY_CHECK_CACHE"])
    base = os.environ.get("LOCALAPPDATA") or os.environ.get("XDG_CACHE_HOME") or str(Path.home() / ".cache")
    return Path(base) / "fractal" / "copy-check"


def checkout(source: dict, cache: Path, offline: bool) -> tuple[Path | None, str]:
    """The source's files at its pinned commit, fetched if the cache lacks them: (directory, why not)."""
    name, commit = source["name"], source["commit"]
    where = cache / f"{name}-{commit[:12]}"
    done = where / ".copy-check-complete"
    if not done.exists():
        if offline:
            return None, f"not in the cache ({where}), and --offline forbids fetching it"
        where.mkdir(parents=True, exist_ok=True)
        steps = [("init", "-q"), ("config", "core.autocrlf", "false"), ("config", "core.longpaths", "true"),
                 ("config", "core.symlinks", "false"), ("fetch", "-q", "--depth", "1", source["url"], commit),
                 ("checkout", "-q", "--detach", "FETCH_HEAD")]
        for step in steps:
            ran = git(*step, cwd=where, check=False)
            if ran.returncode != 0:
                return None, f"git {step[0]} failed: {ran.stderr.strip().splitlines()[-1] if ran.stderr.strip() else 'no message'}"
        done.write_text(commit + "\n", encoding="utf-8")
    head = git("rev-parse", "HEAD", cwd=where, check=False).stdout.strip()
    if head != commit:
        return None, f"the cache holds {head or 'nothing'}, not the pinned {commit}: remove {where}"
    if source.get("tree"):
        tree = git("rev-parse", "HEAD^{tree}", cwd=where, check=False).stdout.strip()
        if tree != source["tree"]:
            return None, f"its tree is {tree}, not the pinned {source['tree']}"
    return where, ""


def source_files(where: Path, leave_out: set[str]) -> dict[str, str]:
    listed = git("ls-files", "-z", cwd=where).stdout.split("\0")
    found = {}
    for path in listed:
        if not path or path in leave_out or language(path) is None:
            continue
        try:
            found[path] = (where / path).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
    return found


COPIED_ROW = re.compile(r"^\| `([^`]+)` \| (?:header|record only) \| \d+ \| `[0-9a-f]{64}` \|")


def copied_paths(root: Path) -> list[str]:
    """The files PROVENANCE.md lists as copied from Temporal-5D (its "Copied files" table)."""
    text = (root / "PROVENANCE.md").read_text(encoding="utf-8")
    return [m.group(1) for line in text.splitlines() if (m := COPIED_ROW.match(line))]


def unchanged_lines(mine: str, theirs: str) -> set[int]:
    """The lines of `mine` (1-based) that stand in `theirs` too, in order: the copy's own text."""
    a, b = theirs.splitlines(), mine.splitlines()
    kept: set[int] = set()
    for tag, _, _, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag == "equal":
            kept.update(range(j1 + 1, j2 + 1))
    return kept


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cache", help="where the pinned sources are kept: outside the repository")
    ap.add_argument("--offline", action="store_true", help="never fetch")
    ap.add_argument("--json", help="also write the report here")
    ap.add_argument("--root", default=str(ROOT), help=argparse.SUPPRESS)
    ap.add_argument("--config", default=str(CONFIG), help=argparse.SUPPRESS)
    a = ap.parse_args()
    root = Path(a.root).resolve()
    config = tomllib.loads(Path(a.config).read_text(encoding="utf-8"))
    limits = Limits(**config.get("match", {}))
    cache = Path(a.cache).resolve() if a.cache else default_cache().resolve()
    if cache == root or root in cache.parents:
        print(f"the cache ({cache}) is inside the repository: the sources must stay outside it", file=sys.stderr)
        return 1
    tree, fenced = tree_files(root)
    copied = set(copied_paths(root))
    sources: dict[str, dict[str, str]] = {}
    engines: dict[str, str] = {}
    unchanged: dict[str, dict[str, set[int]]] = {}
    problems: list[str] = []
    if len(fenced) > 1:
        # Only the oracle harness's directory is meant to be left out. A submodule anywhere else would
        # take its whole top-level directory out of the check without a word.
        problems.append(f"submodules under more than one top-level directory ({', '.join(fenced)}): "
                        "all of them would be left out of the check")
    for source in config["source"]:
        where, why = checkout(source, cache, a.offline)
        if where is None:
            problems.append(f"{source['name']}: {why}")
            continue
        engines[source["name"]] = source.get("engine", source["name"])
        uncopied_only = bool(source.get("uncopied_only"))
        sources[source["name"]] = source_files(where, copied if uncopied_only else set())
        if uncopied_only:
            own: dict[str, set[int]] = {}
            for path in copied & set(tree):
                theirs = where / path
                if theirs.is_file():
                    own[path] = unchanged_lines(tree[path], theirs.read_text(encoding="utf-8", errors="replace"))
            unchanged[source["name"]] = own
    report = compare(tree, sources, limits, unchanged, engines)
    waivers = {w["id"]: w for w in config.get("waiver", [])}
    used: set[str] = set()
    for finding in report.findings:
        identity = finding.identity(tree[finding.path].splitlines())
        # A match is waived by its waiver's reason: a waiver that gives none excuses nothing.
        finding.waived = str(waivers.get(identity, {}).get("reason", "")).strip()
        if finding.waived:
            used.add(identity)
    open_findings = [f for f in report.findings if not f.waived]
    for identity in sorted(set(waivers) - used):
        why = "excuses nothing" if str(waivers[identity].get("reason", "")).strip() else "gives no reason"
        problems.append(f"waiver {identity[:16]}... ({waivers[identity].get('path', '?')}) {why}: remove it")
    print(f"copy check: {report.files} files of this repository against "
          + ", ".join(f"{name} ({count} files)" for name, count in report.source_files.items()))
    print(f"  {len(open_findings)} match(es) to settle, {len(report.findings) - len(open_findings)} waived; "
          f"{report.common} run(s) of tokens shared by two or more engines and {report.own_text} inside copied text left as it was, not reported")
    for finding in report.findings:
        identity = finding.identity(tree[finding.path].splitlines())
        print(f"  {'waived ' if finding.waived else 'MATCH  '}{finding.shown()}" + (f" [{finding.waived}]" if finding.waived else f"  id {identity}"))
    for problem in problems:
        print(f"  PROBLEM {problem}")
    if a.json:
        Path(a.json).write_text(json.dumps({
            "files": report.files, "sources": report.source_files, "common": report.common, "own_text": report.own_text,
            "findings": [vars(f) for f in report.findings], "problems": problems}, indent=1), encoding="utf-8")
    return 1 if open_findings or problems else 0


if __name__ == "__main__":
    sys.exit(main())

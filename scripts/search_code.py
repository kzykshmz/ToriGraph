#!/usr/bin/env python3
"""Zero-dependency UTF-8 code search CLI that avoids Windows PowerShell quoting/pipe hangs."""

from __future__ import annotations

import argparse
import fnmatch
import pathlib
import re
import sys
from typing import Iterable, List

SKIP_DIRS = {
    ".git",
    ".deps",
    ".tools",
    "build",
    "build-asan",
    "build-ccache-probe",
    "dist",
    "3rdparty",
    "__pycache__",
    ".pytest_cache",
    ".ruff_cache",
}


def iter_files(roots: List[pathlib.Path], globs: List[str]) -> Iterable[pathlib.Path]:
    for root in roots:
        if root.is_file():
            if not globs or any(fnmatch.fnmatch(root.name, g) for g in globs):
                yield root
            continue
        if not root.is_dir():
            continue
        for p in sorted(root.rglob("*")):
            if not p.is_file():
                continue
            if any(part in SKIP_DIRS or part.startswith("build-") for part in p.parts):
                continue
            if globs and not any(fnmatch.fnmatch(p.name, g) for g in globs):
                continue
            yield p


def main() -> int:
    parser = argparse.ArgumentParser(description="Search repository source files safely in UTF-8.")
    parser.add_argument("pattern", help="Regex pattern (or literal string with --fixed)")
    parser.add_argument("paths", nargs="*", help="Files or directories to search (default: current directory)")
    parser.add_argument("-F", "--fixed", action="store_true", help="Treat pattern as a literal substring")
    parser.add_argument("-i", "--ignore-case", action="store_true", help="Case-insensitive match")
    parser.add_argument("-g", "--glob", action="append", default=[], help="Filename glob filter (repeatable)")
    parser.add_argument("-C", "--context", type=int, default=0, help="Lines of before/after context")
    parser.add_argument("-n", "--limit", type=int, default=200, help="Maximum matched lines to print (0 = unlimited)")
    args = parser.parse_args()

    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

    flags = re.IGNORECASE if args.ignore_case else 0
    pat = re.escape(args.pattern) if args.fixed else args.pattern
    regex = re.compile(pat, flags)

    roots = [pathlib.Path(p) for p in (args.paths or ["."])]
    printed = 0
    for fpath in iter_files(roots, args.glob):
        try:
            raw = fpath.read_bytes()
        except OSError:
            continue
        if b"\x00" in raw[:4096]:
            continue
        lines = raw.decode("utf-8", errors="replace").splitlines()
        matches = [i for i, ln in enumerate(lines) if regex.search(ln)]
        if not matches:
            continue
        rel = str(fpath).replace("\\", "/")
        shown_idx = set()
        for m_idx in matches:
            lo = max(0, m_idx - max(0, args.context))
            hi = min(len(lines) - 1, m_idx + max(0, args.context))
            for k in range(lo, hi + 1):
                if k in shown_idx:
                    continue
                shown_idx.add(k)
                sep = ":" if k == m_idx else "-"
                print(f"{rel}{sep}{k + 1}{sep}{lines[k]}")
                if k == m_idx:
                    printed += 1
                    if args.limit > 0 and printed >= args.limit:
                        return 0
    return 0 if printed > 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())

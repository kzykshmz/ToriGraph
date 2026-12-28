#!/usr/bin/env python3
"""Check the documentation (standard library only, a few seconds).

Checks:
  1. Relative links and #anchors in the .md / .html files resolve (GitHub heading rules).
     Links to this repository's own files on github.com (blob/tree main) are checked too.
  2. Each user guide exists in Japanese and English, and the two link to each other.
  3. RPC methods, ToriGraph.exe options and TORIGRAPH_* variables named in the docs exist in the source.
  4. The defaults given in python/API*.md are those of app.describe_api (which
     python/tests/test_describe_api_defaults.py compares with what the server does).
  5. Menu paths in bold (**File → Import**) use names that the program shows in that language.

Not checked: 3rdparty/, ChangeLog.md and the dated development records in docs/.
"""

from __future__ import annotations

import html
import pathlib
import re
import subprocess
import sys
import unicodedata
from typing import Dict, Iterable, List, Set, Tuple
from urllib.parse import unquote

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO_URL_RE = re.compile(r"^https://github\.com/kzykshmz/ToriGraph/(?:blob|tree)/main/?(.*)$")

EXCLUDED = re.compile(
    r"^(?:3rdparty/|\.agents/|\.claude/|docs/review/|docs/superpowers/|docs/ToriGraph_[^/]*\.md$|ChangeLog\.md$)"
)

# (Japanese, English)
PAIRS: List[Tuple[str, str]] = [
    ("README.ja.md", "README.md"),
    ("python/README.md", "python/README.en.md"),
    ("python/API.ja.md", "python/API.md"),
    ("manual/index.html", "manual/index.en.html"),
]
# docs/*.md files that are written in one language on purpose
SINGLE_LANGUAGE = {"architecture.md", "credits.md", "dev-records.md", "fast-debugging.md"}

# Options in the docs that belong to git, pip, cmake or our own scripts, not to ToriGraph.exe
FOREIGN_OPTIONS = set(
    "--recursive --init --build --parallel --preset --target --fix --sources --list-suites --legacy-only".split()
)

FENCE_RE = re.compile(r"^\s*(```+|~~~+)")
MD_LINK_RE = re.compile(r"!?\[(?:[^\[\]]|\[[^\[\]]*\])*\]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")
HTML_LINK_RE = re.compile(r"""<(?:a|img|link|source)\b[^>]*?\b(?:href|src)\s*=\s*["']([^"']+)["']""", re.IGNORECASE)
HTML_ID_RE = re.compile(r"""<[a-z][^>]*?\s(?:id|name)\s*=\s*["']([^"']+)["']""", re.IGNORECASE)
HEADING_RE = re.compile(r"^ {0,3}(#{1,6})\s+(.*?)(?:\s+#+)?\s*$")
ENV_RE = re.compile(r"\bTORIGRAPH_[A-Z0-9_]*[A-Z0-9]\b")
OPTION_RE = re.compile(r"(?<![\w-])--[a-z][a-z0-9-]*")
RPC_TABLE_RE = re.compile(r'^\s*\{\s*"([a-z][a-z0-9_]*(?:\.[a-z][a-z0-9_]*)?)",', re.MULTILINE)


def repo_files() -> List[str]:
    out = subprocess.run(
        ["git", "-c", "core.quotepath=false", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
        cwd=str(ROOT),
        check=True,
        stdout=subprocess.PIPE,
    ).stdout.decode("utf-8")
    return sorted({p for p in out.split("\0") if p and (ROOT / p).is_file()})


def read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8-sig", errors="replace")


def without_fences(text: str) -> List[str]:
    """Return the lines with fenced code blocks blanked out, keeping the line numbers."""
    lines: List[str] = []
    fence = ""
    for line in text.splitlines():
        m = FENCE_RE.match(line)
        if fence:
            if m and m.group(1).startswith(fence):
                fence = ""
            lines.append("")
        elif m:
            fence = m.group(1)
            lines.append("")
        else:
            lines.append(line)
    return lines


def github_slug(heading: str) -> str:
    text = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", heading)
    text = html.unescape(re.sub(r"<[^>]+>", "", text)).replace("`", "")
    text = re.sub(r"\*+([^*]+)\*+", r"\1", text).strip().lower()
    kept = []
    for ch in text:
        if ch == " ":
            kept.append("-")
        elif ch in "-_" or unicodedata.category(ch)[0] in "LNM":
            kept.append(ch)
    return "".join(kept)


def anchors_of(rel: str, cache: Dict[str, Set[str]]) -> Set[str]:
    if rel not in cache:
        text = read(rel)
        found: Set[str] = set(HTML_ID_RE.findall(text))
        if rel.endswith(".md"):
            seen: Dict[str, int] = {}
            for line in without_fences(text):
                h = HEADING_RE.match(line)
                if h:
                    slug = github_slug(h.group(2))
                    n = seen.get(slug, 0)
                    seen[slug] = n + 1
                    found.add(slug if n == 0 else f"{slug}-{n}")
        cache[rel] = found
    return cache[rel]


def links_of(rel: str) -> Iterable[Tuple[int, str]]:
    is_md = rel.endswith(".md")
    lines = without_fences(read(rel)) if is_md else read(rel).splitlines()
    for no, line in enumerate(lines, 1):
        if is_md:
            # Code inside a link text ([`x`](y)) is fine; a link inside code is not a link.
            line = re.sub(r"(`+)(?:(?!\1).)+?\1", "code", line)
        targets = HTML_LINK_RE.findall(line)
        if is_md:
            targets += MD_LINK_RE.findall(line)
        for target in targets:
            yield no, html.unescape(target)


def resolve(rel: str, target: str) -> Tuple[str, str]:
    """Return (path relative to the repository, anchor); the path is empty for an external link."""
    own = REPO_URL_RE.match(target)
    if own:
        path, _, anchor = own.group(1).partition("#")
        return unquote(path).rstrip("/") or ".", unquote(anchor)
    if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target) or target.startswith("//"):
        return "", ""
    path, _, anchor = target.partition("#")
    path = unquote(path.split("?", 1)[0])
    if not path:
        return rel, unquote(anchor)
    base = ROOT if path.startswith("/") else (ROOT / rel).parent
    full = pathlib.Path(base, path.lstrip("/")).resolve()
    try:
        return full.relative_to(ROOT).as_posix(), unquote(anchor)
    except ValueError:
        return "(outside the repository)", ""


def check_links(docs: List[str], files: Set[str]) -> List[str]:
    errors: List[str] = []
    cache: Dict[str, Set[str]] = {}
    folders = {"."} | {p.as_posix() for f in files for p in pathlib.PurePosixPath(f).parents}
    for rel in docs:
        for no, target in links_of(rel):
            path, anchor = resolve(rel, target)
            if not path:
                continue
            if path not in files and path not in folders:
                errors.append(f"{rel}:{no}: broken link: {target}")
            elif anchor and path.endswith((".md", ".html")) and anchor not in anchors_of(path, cache):
                errors.append(f"{rel}:{no}: no such heading: {target}")
    return errors


def check_pairs(docs: List[str], files: Set[str]) -> List[str]:
    errors: List[str] = []
    pairs = set(PAIRS)
    for rel in docs:
        if rel.startswith("docs/") and rel.count("/") == 1 and rel[5:] not in SINGLE_LANGUAGE:
            stem = rel[:-6] if rel.endswith(".ja.md") else rel[:-3]
            pairs.add((stem + ".ja.md", stem + ".md"))
    for ja, en in sorted(pairs):
        missing = [p for p in (ja, en) if p not in files]
        if missing:
            errors.append(f"{missing[0]}: missing translation ({ja} / {en})")
        elif ja.endswith(".md"):  # the app opens the F1 guide in the language in use
            for src, dst in ((ja, en), (en, ja)):
                if not any(resolve(src, target)[0] == dst for _, target in links_of(src)):
                    errors.append(f"{src}: does not link to {dst}")
    return errors


def source_text(files: Iterable[str]) -> str:
    dirs = ("libscidavis/src/", "scidavis/src/", "python/", "scripts/", ".github/")
    exts = (".cpp", ".h", ".py", ".ps1", ".yml", ".txt", ".json")
    names = [f for f in files if (f.startswith(dirs) or "/" not in f) and f.endswith(exts)]
    return "\n".join(read(f) for f in names if f != "scripts/check_docs.py")


def check_names(docs: List[str], files: Set[str]) -> List[str]:
    env_known = set(ENV_RE.findall(source_text(files)))
    options_known = set(FOREIGN_OPTIONS)
    options_known |= set(OPTION_RE.findall(read("scidavis/src/main.cpp")))
    options_known |= set(OPTION_RE.findall(read("libscidavis/src/ApplicationWindow.cpp")))
    rpc_known = set(RPC_TABLE_RE.findall(read("libscidavis/src/PythonAutomationServer.cpp")))
    domains = {m.split(".", 1)[0] for m in rpc_known if "." in m}
    if len(rpc_known) < 50:
        return ["scripts/check_docs.py: cannot read the RPC method table in PythonAutomationServer.cpp"]
    # In Python examples `app`, `table`, `graph` ... may be SDK objects, so SDK methods are accepted.
    client = read("python/torigraph/client.py")
    sdk = set(re.findall(r"^\s+def ([a-z]\w*)\(", client, re.MULTILINE))
    sdk |= set(re.findall(r"^\s+([a-z]\w*) = _deprecated_alias\(", client, re.MULTILINE))
    sdk |= set(re.findall(r"^\s+self\.([a-z]\w*) = _\w+Domain\(self\)", client, re.MULTILINE))
    rpc_re = re.compile(r"(?<![\w./\\-])(" + "|".join(sorted(domains)) + r")\.((?!py\b)[a-z][a-z0-9_]*)\b(?![./]\w)")
    code_re = re.compile(r"`([^`\n]+)`|<code>([^<]+)</code>|<sub>([^<]+)</sub>")
    errors: List[str] = []
    for rel in docs:
        if rel.startswith(".github/"):
            continue
        text = read(rel)
        prose = without_fences(text) if rel.endswith(".md") else text.splitlines()
        for no, (line, plain) in enumerate(zip(text.splitlines(), prose), 1):
            for name in ENV_RE.findall(line):
                if name not in env_known:
                    errors.append(f"{rel}:{no}: unknown variable: {name}")
            spans = [html.unescape("".join(g)) for g in code_re.findall(line)] if plain else [line]
            for span in spans:
                for opt in OPTION_RE.findall(span):
                    if opt not in options_known:
                        errors.append(f"{rel}:{no}: unknown option: {opt}")
                for domain, name in rpc_re.findall(span):
                    if f"{domain}.{name}" not in rpc_known and name not in sdk:
                        errors.append(f"{rel}:{no}: unknown RPC method: {domain}.{name}")
    return errors


def default_value(text: str) -> object:
    text = text.strip().strip("'\"")
    if text in ("None", "null", ""):
        return None
    try:
        return float(text)
    except ValueError:
        return text.lower()


def check_defaults() -> List[str]:
    """name=value in the API tables against the signature or the parameter list of describe_api."""
    arg_re = re.compile(r"(\w+)\s*=\s*('[^']*'|\"[^\"]*\"|[^,;)\[]+)")
    known: Dict[str, str] = {}
    table = read("libscidavis/src/PythonAutomationServer.cpp")
    for m in re.finditer(r'\{ "([a-z0-9_]+\.[a-z0-9_]+)", "\w+",((?:\s*"(?:[^"\\]|\\.)*",?)+)', table):
        literals = re.sub(r'(?<!\\)"\s*"', "", m[2])  # adjacent parts of one string
        signature, _summary, parameters = (re.findall(r'"((?:[^"\\]|\\.)*)"', literals) + [""] * 3)[:3]
        known[m[1]] = f"{signature};{parameters}".replace('\\"', '"')
    errors: List[str] = []
    for rel in ("python/API.md", "python/API.ja.md"):
        for no, line in enumerate(read(rel).splitlines(), 1):
            m = re.match(r"\| `\w+\.\w+\((.*)\)`<br><sub>([\w.]+)</sub>", line)
            if not m or m[2] not in known:
                continue
            # "name:str='x'[x|y]" (parameters) and "name='x'" (signature) both count
            real = arg_re.findall(re.sub(r"(\w+):[\w|\[\]]+=", r"\1=", known[m[2]]))
            for name, value in arg_re.findall(m[1]):
                values = [default_value(v) for n, v in real if n == name]
                if value != "…" and any(v is not None for v in values) and default_value(value) not in values:
                    errors.append(f"{rel}:{no}: {m[2]}: default of {name} is not {value}")
    return errors


def menu_name(text: str) -> str:
    """A menu name without its access key, dots and spaces, which the docs may write differently."""
    text = re.sub(r"\(&\w\)", "", text).replace("&", "")
    return re.sub(r"[\s.…]+", "", text)


def check_menus(docs: List[str], files: Set[str]) -> List[str]:
    """Each part of a bold menu path must be a text of the program, in Japanese a translation in use."""
    literal = r'(?:u8)?"(?:[^"\\\n]|\\.)*"'
    joined = rf"{literal}(?:\s*{literal})*"
    pair = rf"({joined})\s*\)?\s*,\s*(?:\w+(?:::\w+)*\(\s*)?({joined})"  # also QStringLiteral("...")

    def decode(source: str) -> str:
        body = "".join(re.findall(r'"((?:[^"\\\n]|\\.)*)"', source))
        if "\\" not in body:
            return body
        body = re.sub(r"\\u([0-9A-Fa-f]{4})", lambda m: chr(int(m[1], 16)), body)
        raw = re.sub(rb"\\x([0-9A-Fa-f]{2})", lambda m: bytes([int(m[1], 16)]), body.encode("utf-8"))
        return re.sub(r"\\(.)", r"\1", raw.decode("utf-8", "replace"))

    english: Set[str] = set()
    in_code: Dict[str, Set[str]] = {}
    for rel in files:
        if rel.startswith("libscidavis/src/") and rel.endswith((".cpp", ".h")):
            text = read(rel)
            english |= {menu_name(decode(m)) for m in re.findall(joined, text)}
            if text.isascii() and "\\x" not in text:
                continue  # no Japanese in this file
            for m in re.finditer(pair, text):
                ja = decode(m[2])
                if not ja.isascii():
                    in_code.setdefault(decode(m[1]), set()).add(menu_name(ja))
    # A translation registered in the code replaces the one in the dictionary.
    japanese = {name for names in in_code.values() for name in names}
    for line in read("libscidavis/src/i18n/ja_dictionary.tsv").splitlines():
        cells = line.split("\t")
        if len(cells) > 1 and not line.startswith("#") and cells[0] not in in_code:
            japanese.add(menu_name(cells[1]))
    if len(english) < 1000 or len(japanese) < 1000:
        return ["scripts/check_docs.py: cannot read the texts of the program"]
    windows = {menu_name(n) for n in ("More info", "Run anyway", "詳細情報", "実行")}  # not ToriGraph's
    errors: List[str] = []
    for rel in docs:
        is_md = rel.endswith(".md")
        for no, line in enumerate(without_fences(read(rel)) if is_md else read(rel).splitlines(), 1):
            for path in re.findall(r"\*\*([^*]+→[^*]+)\*\*" if is_md else r"<b>([^<]+→[^<]+)</b>", line):
                known = english if path.isascii() or re.sub(r"[→…–]", "", path).isascii() else japanese
                for part in html.unescape(path).split("→"):
                    if menu_name(part) not in known | windows:
                        errors.append(f"{rel}:{no}: no such menu name: {part.strip()}")
    return errors


def main() -> int:
    files = set(repo_files())
    docs = [f for f in sorted(files) if f.endswith((".md", ".html")) and not EXCLUDED.match(f)]
    errors = check_links(docs, files) + check_pairs(docs, files) + check_names(docs, files) + check_defaults()
    errors += check_menus(docs, files)
    for err in errors:
        print(err)
    if errors:
        print(f"check_docs: {len(errors)} problem(s) in {len(docs)} files")
        return 1
    print(f"check_docs: OK ({len(docs)} files)")
    return 0


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.exit(main())

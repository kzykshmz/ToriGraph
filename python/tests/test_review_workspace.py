"""Regression tests for the workspace: names in the guides and formats in the command line help."""

from __future__ import annotations

import os
import subprocess
from pathlib import Path

import torigraph as tg

ROOT = Path(__file__).resolve().parents[2]


def test_first_graph_guides_name_the_buttons_as_the_program_does(tg_app: tg.Session) -> None:
    guides = {
        "en": ("README.md", "docs/getting-started.md", "manual/index.en.html"),
        "ja": ("README.ja.md", "docs/getting-started.ja.md", "manual/index.html"),
    }
    before = tg_app.get_language()
    try:
        for language, files in guides.items():
            tg_app.set_language(language)
            nodes = tg_app.gui_tree(visible_only=False, name_contains="OriginTb2D_")["nodes"]
            names = {n["name"]: n["accessible_name"] for n in nodes if "accessible_name" in n}
            line_symbol, scatter = names["OriginTb2D_LineSymbolBtn"], names["OriginTb2D_ScatterBtn"]
            for file in files:
                text = (ROOT / file).read_text(encoding="utf-8")
                assert line_symbol in text, (file, line_symbol)
                for wrong in ("Symbol Plot", "Scatter Plot", "シンボルプロット"):
                    assert wrong not in text, (file, line_symbol, scatter)
    finally:
        tg_app.set_language(before)


def test_help_names_the_files_that_can_be_opened(torigraph_exe: Path) -> None:
    out = subprocess.run(
        [str(torigraph_exe), "--headless", "--help"], env=dict(os.environ), capture_output=True, timeout=60
    ).stdout.decode("utf-8")
    line = next(s for s in out.splitlines() if ".sciprj.gz" in s)
    for suffix in (".sciprj", ".qti.gz", ".opju", ".opj", ".xlsx", ".xlsm", ".py"):
        assert suffix in line, (suffix, line)

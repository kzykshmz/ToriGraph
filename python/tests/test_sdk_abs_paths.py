"""R9E-01: every SDK method that sends a file path sends it absolute (no ToriGraph process).

``tg.launch`` runs ToriGraph in the folder of ToriGraph.exe, so a relative path sent as
given is resolved there, not in the folder of the Python script.  R8X-04 fixed the five
export methods only; ``open_project("p.sciprj")`` then no longer found the file that
``save_project("p.sciprj")`` had just written.

The methods are collected from the classes themselves, so a new method that takes a path
fails :func:`test_every_path_method_is_covered` until it gets a case here.
"""

from __future__ import annotations

import inspect
import json
import os
import re
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Tuple

import pytest

from torigraph.client import GraphProxy, MatrixProxy, Session, TableProxy, WorkbookProxy


class RecordingTransport:
    """Answers every request with a small generic result and records it."""

    endpoint = "fake://record"

    def __init__(self) -> None:
        self.sent: List[Dict[str, Any]] = []
        self._pending: List[bytes] = []

    def send_line(self, payload: bytes, timeout: Optional[float] = None) -> None:
        req = json.loads(payload.decode("utf-8"))
        self.sent.append(req)
        reply = {"jsonrpc": "2.0", "id": req["id"], "result": {"name": "Table1", "ok": True}}
        self._pending.append(json.dumps(reply).encode("utf-8"))

    def recv_line(self, timeout: Optional[float] = None) -> bytes:
        return self._pending.pop(0)

    def close(self) -> None:
        pass


@pytest.fixture()
def rec() -> RecordingTransport:
    return RecordingTransport()


@pytest.fixture()
def app(rec: RecordingTransport) -> Session:
    return Session(rec)


_CLASSES = (Session, TableProxy, MatrixProxy, GraphProxy, WorkbookProxy)
_PATH_NAME = re.compile(r"(^|_)(path|file|filename|dir|folder|screenshot|recording|deck)$")


def _takes_path(param: inspect.Parameter) -> bool:
    ann = param.annotation if isinstance(param.annotation, str) else repr(param.annotation)
    return "PathLike" in ann or "Path]" in ann or bool(_PATH_NAME.search(param.name))


def _path_methods() -> List[str]:
    """``Class.method`` for every public, non-alias method with a path-like parameter."""
    out = []
    for cls in _CLASSES:
        for name, member in vars(cls).items():
            if name.startswith("_") or not callable(member):
                continue
            if getattr(member, "_torigraph_alias_of", None):
                continue
            params = list(inspect.signature(member).parameters.values())[1:]
            if any(_takes_path(p) for p in params):
                out.append(f"{cls.__name__}.{name}")
    return sorted(out)


# Methods with a path parameter that never send it to ToriGraph as a path:
# to_pptx builds the deck in this Python process (torigraph.pptx), so relative paths
# there already mean the Python process's current directory.
_NOT_SENT = {
    "GraphProxy.to_pptx": "deck is written locally by torigraph.pptx",
    "Session.to_pptx": "deck is written locally by torigraph.pptx",
}

# Each case: (call with relative paths, expected RPC method, {param: relative path sent}).
Case = Tuple[Callable[[Session], Any], str, Dict[str, str]]

_CASES: Dict[str, List[Case]] = {
    "TableProxy.export_csv": [
        (lambda s: s.table("T1").export_csv("out/t.csv"), "table.export_csv", {"path": "out/t.csv"}),
    ],
    "GraphProxy.export": [
        (lambda s: s.graph("G1").export("f.png"), "graph.export", {"path": "f.png"}),
    ],
    "GraphProxy.export_ole": [
        (lambda s: s.graph("G1").export_ole("o.emf"), "graph.export_ole", {"emf_path": "o.emf"}),
    ],
    "GraphProxy.to_python": [
        (lambda s: s.graph("G1").to_python("s.py"), "graph.to_python", {"output_path": "s.py"}),
        (lambda s: s.graph("G1").to_python(path="s2.py"), "graph.to_python", {"output_path": "s2.py"}),
    ],
    "GraphProxy.to_python_script": [
        (lambda s: s.graph("G1").to_python_script("s3.py"), "graph.to_python", {"output_path": "s3.py"}),
    ],
    "Session.open_project": [
        (lambda s: s.open_project("p.sciprj"), "app.open_project", {"path": "p.sciprj"}),
    ],
    "Session.save_project": [
        (lambda s: s.save_project("p.sciprj"), "app.save_project", {"path": "p.sciprj"}),
    ],
    "Session.import_csv": [
        (lambda s: s.import_csv("d/rel.csv"), "app.import_csv", {"path": "d/rel.csv"}),
    ],
    "Session.import_opj": [
        (lambda s: s.import_opj("old.opj"), "app.import_opj", {"path": "old.opj"}),
    ],
    "Session.import_xlsx": [
        (lambda s: s.import_xlsx("book.xlsx"), "app.import_xlsx", {"path": "book.xlsx"}),
    ],
    "Session.export_ole": [
        (lambda s: s.export_ole("G1", "o2.emf"), "graph.export_ole", {"emf_path": "o2.emf"}),
    ],
    "Session.to_python": [
        (lambda s: s.to_python("G1", "s4.py"), "graph.to_python", {"output_path": "s4.py"}),
    ],
    "Session.to_python_script": [
        (lambda s: s.to_python_script("G1", path="s5.py"), "graph.to_python", {"output_path": "s5.py"}),
    ],
    "Session.plot_vasp_dos": [
        (lambda s: s.plot_vasp_dos(doscar_path="v/DOSCAR"), "curvemath.vasp_dos", {"doscar_path": "v/DOSCAR"}),
        (lambda s: s.plot_vasp_dos("v/DOSCAR2"), "curvemath.vasp_dos", {"doscar_path": "v/DOSCAR2"}),
    ],
    "Session.plot_vasp_bands": [
        (
            lambda s: s.plot_vasp_bands(eigenval_path="v/EIGENVAL"),
            "curvemath.vasp_bands",
            {"eigenval_path": "v/EIGENVAL"},
        ),
        (lambda s: s.plot_vasp_bands("v/EIGENVAL2"), "curvemath.vasp_bands", {"eigenval_path": "v/EIGENVAL2"}),
    ],
    "Session.plot_vasp_band_dos": [
        (
            lambda s: s.plot_vasp_band_dos(eigenval_path="v/EIGENVAL", doscar_path="v/DOSCAR"),
            "curvemath.vasp_band_dos",
            {"eigenval_path": "v/EIGENVAL", "doscar_path": "v/DOSCAR"},
        ),
    ],
    "Session.digitize": [
        (lambda s: s.digitize("fig.png"), "digitizer.extract", {"path": "fig.png"}),
        (lambda s: s.digitize(image_path="fig2.png"), "digitizer.extract", {"path": "fig2.png"}),
    ],
    "Session.grab_gui_diagnostic": [
        (lambda s: s.grab_gui_diagnostic("diag.png"), "app.grab_gui_diagnostic", {"path": "diag.png"}),
    ],
    "Session.gui_record_start": [
        (lambda s: s.gui_record_start("r.json"), "gui.record_start", {"path": "r.json"}),
    ],
    "Session.gui_record_stop": [
        (lambda s: s.gui_record_stop("r2.json"), "gui.record_stop", {"path": "r2.json"}),
    ],
    "Session.gui_replay": [
        (
            lambda s: s.gui_replay("r3.json", screenshot="end.png"),
            "gui.replay",
            {"path": "r3.json", "screenshot": "end.png"},
        ),
        (lambda s: s.gui_replay(path="r4.json"), "gui.replay", {"path": "r4.json"}),
    ],
    "Session.gui_screenshot": [
        (lambda s: s.gui_screenshot("shot.png"), "gui.screenshot", {"path": "shot.png"}),
    ],
}


def test_every_path_method_is_covered() -> None:
    found = set(_path_methods())
    covered = set(_CASES) | set(_NOT_SENT)
    missing = sorted(found - covered)
    assert not missing, f"methods taking a file path without a case in _CASES: {missing}"
    stale = sorted(covered - found)
    assert not stale, f"cases for methods that no longer take a path: {stale}"


@pytest.mark.parametrize(
    "case", [(m, i) for m in sorted(_CASES) for i in range(len(_CASES[m]))], ids=lambda c: f"{c[0]}-{c[1]}"
)
def test_relative_paths_are_sent_absolute(
    case: Tuple[str, int],
    app: Session,
    rec: RecordingTransport,
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.chdir(tmp_path)
    call, method, expected = _CASES[case[0]][case[1]]
    call(app)
    sent = [r for r in rec.sent if r["method"] == method]
    assert sent, f"{case[0]} did not send {method}: {[r['method'] for r in rec.sent]}"
    params = sent[-1]["params"]
    for key, rel in expected.items():
        assert key in params, f"{case[0]}: {key} missing from {params}"
        assert os.path.isabs(params[key]), f"{case[0]}: {key}={params[key]!r} is not absolute"
        assert params[key] == str(tmp_path / rel), f"{case[0]}: {key}={params[key]!r}"


def test_path_objects_and_absolute_paths_pass_through(
    app: Session, rec: RecordingTransport, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.chdir(tmp_path)
    app.open_project(Path("sub") / "p.sciprj")
    assert rec.sent[-1]["params"]["path"] == str(tmp_path / "sub" / "p.sciprj")
    target = str(tmp_path / "abs.csv")
    app.import_csv(target)
    assert rec.sent[-1]["params"]["path"] == target


def test_save_and_open_project_send_the_same_file(
    app: Session, rec: RecordingTransport, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.chdir(tmp_path)
    app.save_project("p.sciprj")
    app.open_project("p.sciprj")
    app.table("T1").export_csv("t.csv")
    app.import_csv("t.csv")
    saved, opened, exported, imported = (r["params"]["path"] for r in rec.sent[-4:])
    assert saved == opened == str(tmp_path / "p.sciprj")
    assert exported == imported == str(tmp_path / "t.csv")


def test_omitted_optional_paths_are_not_sent(app: Session, rec: RecordingTransport) -> None:
    app.save_project()
    assert "path" not in rec.sent[-1]["params"]
    app.graph("G1").export_ole()
    assert "emf_path" not in rec.sent[-1]["params"]
    app.gui_record_start()
    assert "path" not in rec.sent[-1]["params"]
    app.plot_vasp_band_dos(band_table="B", dos_table="D")
    p = rec.sent[-1]["params"]
    assert "eigenval_path" not in p and "doscar_path" not in p
    # grab_gui_diagnostic has always sent "" for "use the default location".
    app.grab_gui_diagnostic()
    assert rec.sent[-1]["params"]["path"] == ""


def test_abs_path_helper(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    from torigraph.client import _abs_path

    monkeypatch.chdir(tmp_path)
    assert _abs_path(None) is None
    assert _abs_path("") == ""
    assert _abs_path("  ") == "  "
    assert _abs_path("a.txt") == str(tmp_path / "a.txt")
    assert _abs_path(Path("b") / "c.txt") == str(tmp_path / "b" / "c.txt")
    monkeypatch.setenv("HOME", str(tmp_path / "home"))
    monkeypatch.setenv("USERPROFILE", str(tmp_path / "home"))
    assert _abs_path("~/x.png") == str(tmp_path / "home" / "x.png")
    if os.name == "nt":  # "\\" is a path separator only on Windows
        assert _abs_path("~\\z.png") == str(tmp_path / "home" / "z.png")
    assert _abs_path("~") == str(tmp_path / "home")
    assert _abs_path(str(tmp_path / "home" / "y.png")) == str(tmp_path / "home" / "y.png")
    # R10Q-02: a file name that merely starts with "~" stays in the current folder
    # (Windows expanduser would turn "~draft.sciprj" into C:\Users\draft.sciprj).
    assert _abs_path("~draft.sciprj") == str(tmp_path / "~draft.sciprj")
    assert _abs_path("~tmp/a.csv") == str(tmp_path / "~tmp" / "a.csv")


def test_abs_path_expands_other_users_home_on_posix(monkeypatch: pytest.MonkeyPatch) -> None:
    """R11V-03: on Linux/macOS "~alice/x" still names alice's home folder."""
    import os

    from torigraph.client import _abs_path

    seen = []

    def fake_expanduser(p: str) -> str:
        seen.append(p)
        return "/home/alice/d.csv" if p == "~alice/d.csv" else p

    monkeypatch.setattr(os, "name", "posix")
    monkeypatch.setattr(os.path, "expanduser", fake_expanduser)
    monkeypatch.setattr(os.path, "abspath", lambda p: p)
    assert _abs_path("~alice/d.csv") == "/home/alice/d.csv"
    assert seen == ["~alice/d.csv"]

"""Regression tests for the import of Origin project files (review round 4)."""

from __future__ import annotations

import struct
from pathlib import Path
from typing import Iterator

import pytest

import torigraph as tg

TEST_DATA = Path(__file__).resolve().parents[2] / "test"


@pytest.fixture()
def fresh_app(torigraph_exe: Path) -> Iterator[tg.Session]:
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        app.new_project(force=True)
        yield app


def _header(size: int, **fields: bytes) -> bytes:
    """A header block of Origin's binary .opju: <80> <length> <literals and runs of zeros>."""
    raw = bytearray(size)
    for name, value in fields.items():
        at = int(name[1:], 16)
        raw[at : at + len(value)] = value
    code = bytearray()
    i = 0
    while i < size:
        zeros = 0
        while i + zeros < size and zeros < 66 and raw[i + zeros] == 0:
            zeros += 1
        if zeros >= 3:
            code.append(0x80 | (zeros - 3))
            i += zeros
        else:
            code += bytes([1, raw[i]])
            i += 1
    length = len(code)
    return b"\x80" + bytes([length & 0x7F | 0x80, length >> 7]) + bytes(code)


def _dataset(name: bytes, values: list[float], payload: bytes | None = None) -> bytes:
    n = len(values)
    if payload is None:
        cells = b"".join(b"\x01\x50" + struct.pack("<d", v) for v in values)
        payload = bytes([5, n, 0xFF, 0xFF, n, 0]) + cells + b"\xce\xfa"
    rows = struct.pack("<III", n, 0, n)
    return (
        _header(147, x16=b"\x21\x61", x19=rows, x3d=b"\x0a", x58=name)
        + b"\x18"
        + struct.pack("<QQQ", 10 * n, len(payload), 0)
        + b"\x0a"
        + payload
        + bytes(4)
    )


def _write_opju(path: Path) -> Path:
    window = [_header(195, x2=n, x45=t) + b"\0" for n, t in ((b"Book1", b"ORIGIN"), (b"G1", b"LINE"))]
    columns = b"".join(
        _header(519, x0=b"\x10", x4=bytes([i + 1]), x11=role, x12=name) + bytes(2)
        for i, (role, name) in enumerate(((b"\x03", b"A"), (b"\0", b"B")))
    )
    path.write_bytes(
        b"CPYUA 4.3811 178\n\x7c\0\0\0\n"
        + b"\x02" * 0x7C
        + b"\n\0\0\0\0\n"
        + _dataset(b"Book1_A", [1.0, 2.0])
        + _dataset(b"Book1_B", [3.0, 4.0])
        + _dataset(b"Book1_C", [5.0, 6.0], b"\x09\x01\x02\x03")
        + b"\0\0\0\0\0\n"
        + window[0]
        + columns
        + window[1]
    )
    return path


def test_import_opju_says_what_was_not_imported(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    path = _write_opju(tmp_path / "a.opju")
    for call in (app.import_opj, lambda p: app.call("app.open_project", path=str(p), force=True)):
        res = call(path)
        assert res["tables"] == 1 and res["graphs"] == 0
        assert (res["skipped_graphs"], res["skipped_matrices"], res["skipped_datasets"]) == (1, 0, 1)
        assert any("graph window" in w for w in res["warnings"])
        assert any("cell masks" in w for w in res["warnings"])
        app.new_project(force=True)


def test_own_table_keeps_its_name_after_origin_import(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    own = app.create_table({"x": [1.0, 2.0], "y": [10.0, 20.0]}, name="Book1")
    app.import_opj(_write_opju(tmp_path / "a.opju"))
    states = app.create_table({"x": [1.0], "y": [2.0]}, name="USstates")
    app.import_opj(TEST_DATA / "USstates.opj")
    assert own.get_column(1) == [10.0, 20.0]
    assert states.get_column(1) == [2.0]
    own.set_column(1, [7.0, 8.0])
    project = tmp_path / "p.sciprj"
    app.save_project(project)
    app.open_project(project, force=True)
    assert app.table("Book1").get_column(1) == [7.0, 8.0]
    others = [w["name"] for w in app.call("app.list_windows", type="Table")["windows"]]
    imported = [n for n in others if n.startswith("Book") and n != "Book1"]
    assert [app.table(n).get_column(1) for n in imported] == [[3.0, 4.0]]


def test_graph_of_opj_lies_on_its_page(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    app.import_opj(TEST_DATA / "USstates.opj")
    g = app.graph("Graph1")
    g.export(tmp_path / "a.png", dpi=100)
    g.fit_layers_to_page()
    g.export(tmp_path / "b.png", dpi=100)
    assert (tmp_path / "a.png").read_bytes() == (tmp_path / "b.png").read_bytes()

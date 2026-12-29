"""Regression tests for date/time columns, date axes and the layout of Excel sheets."""

from __future__ import annotations

from pathlib import Path
from typing import Any, Iterator, Sequence
from xml.sax.saxutils import escape

import pytest

import torigraph as tg
from test_review_io import _write_xlsx


@pytest.fixture()
def fresh_app(torigraph_exe: Path) -> Iterator[tg.Session]:
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        app.new_project(force=True)
        yield app


def _book(path: Path, rows: Sequence[Sequence[Any]]) -> Path:
    cells = ""
    for r, row in enumerate(rows, 1):
        cells += f'<row r="{r}">'
        for c, value in enumerate(row):
            ref = f"{chr(65 + c)}{r}"
            if isinstance(value, str):
                cells += f'<c r="{ref}" t="inlineStr"><is><t>{escape(value)}</t></is></c>'
            elif value is not None:
                cells += f'<c r="{ref}"><v>{value!r}</v></c>'
        cells += "</row>"
    return _write_xlsx(path, cells, "0.00")


# --- rows of an Excel sheet -----------------------------------------------------------------------


def _sheets(app: tg.Session, tmp_path: Path, name: str, rows: Sequence[Sequence[Any]]) -> Any:
    (t,) = app.import_xlsx(_book(tmp_path / f"{name}.xlsx", rows))
    info = app.call("table.get_info", table=t.name)
    return t, info["rows"], [c["name"] for c in info["columns"]]


XY = [["x", "y"]]


@pytest.mark.parametrize(
    "name, rows, count, names",
    [
        ("one", [["load"]] + [["over" if i == 5 else i * 1.5] for i in range(1, 31)], 30, ["load"]),
        (
            "two",
            [["a", "b"]]
            + [["over" if i == 5 else i, "bad" if i == 8 else i * 2] for i in range(1, 31)],
            30,
            ["a", "b"],
        ),
        ("foot", XY + [[i, i * i] for i in range(1, 11)] + [["Remark", "outlier"], [99, 98]], 12, "xy"),
        (
            "again",
            XY + [[i, i * i] for i in range(1, 51)] + XY + [[i, i * 3] for i in range(1, 6)],
            56,
            "xy",
        ),
    ],
)
def test_excel_rows_above_a_text_row_are_kept(
    tg_app: tg.Session, tmp_path: Path, name: str, rows: Any, count: int, names: Any
) -> None:
    _, got, cols = _sheets(tg_app, tmp_path, name, rows)
    assert (got, cols) == (count, list(names))


def test_excel_preamble_numbers_are_left_out_with_a_notice(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    table = [["Time", "Load"], ["s", "N"]] + [[i, 2 * i] for i in range(12)]
    rows = [["No", "w"], [1, 10], [2, 11], [3, 12]] + table
    with pytest.warns(UserWarning, match=r"3 row\(s\) of numbers above"):
        _, got, cols = _sheets(tg_app, tmp_path, "params", rows)
    assert (got, cols) == (12, ["Time", "Load"])


@pytest.mark.parametrize(
    "rows, count, names",
    [
        ([["Alloy", 2020, 2021, 2022], ["A", 1, 2, 3], ["B", 4, 5, 6]], 2, ["Alloy", "2020", "2021", "2022"]),
        ([["Sample", 0, 5, 10], ["7075-1", 0.1, 0.2, 0.3], ["7075-2", 0.1, 0.2, 0.4]], 2, ["Sample", "0", "5", "10"]),
        # no names: labels of the same kind in every row, or numbers that are data
        ([["A", 1, 2], ["B", 3, 4], ["C", 5, 6]], 3, None),
        ([["S1", 100, 200], ["S2", 110, 210]], 2, None),
        ([["Al", 26.98, 2.7], ["Fe", 55.85, 7.87]], 2, None),
    ],
)
def test_excel_names_that_are_numbers(
    tg_app: tg.Session, tmp_path: Path, rows: Any, count: int, names: Any
) -> None:
    t, got, cols = _sheets(tg_app, tmp_path, "names", rows)
    assert got == count
    if names:
        assert cols == names
        assert t.get_column(1) == [r[1] for r in rows[1:]]

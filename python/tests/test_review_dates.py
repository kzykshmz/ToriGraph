"""Regression tests for date/time columns, date axes and the layout of Excel sheets."""

from __future__ import annotations

import datetime as dt
import os
import warnings
from pathlib import Path
from typing import Any, Iterator, List, Optional, Sequence
from xml.sax.saxutils import escape

import pytest

import torigraph as tg
from test_review_io import _write_xlsx

UNREADABLE = r"could not be read as a date/time"


@pytest.fixture()
def fresh_app(torigraph_exe: Path) -> Iterator[tg.Session]:
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        app.new_project(force=True)
        yield app


def _stamps(start: dt.datetime, step: dt.timedelta, count: int) -> List[str]:
    return [(start + k * step).strftime("%Y-%m-%d %H:%M:%S.000") for k in range(count)]


def _mode(app: tg.Session, table: tg.TableProxy, col: str) -> str:
    return app.call("table.get_column_meta", table=table.name, col=col)["mode"]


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


# --- date axes in a time zone with daylight saving time -------------------------------------------


@pytest.mark.parametrize("zone", ["EST5EDT", None])
@pytest.mark.parametrize("start", [dt.datetime(2026, 3, 7), dt.datetime(2026, 10, 31)])
def test_plotted_times_keep_the_differences_of_the_worksheet(
    torigraph_exe: Path, zone: Optional[str], start: dt.datetime
) -> None:
    """48 h across the night the clocks change; the TZ variable is set for the test process only."""
    env = dict(os.environ)
    if zone:
        env["TZ"] = zone
    old = os.environ.get("TZ")
    try:
        if zone:
            os.environ["TZ"] = zone
        app = tg.launch(exe_path=torigraph_exe, headless=True, language="en")
    finally:
        if old is None:
            os.environ.pop("TZ", None)
        else:
            os.environ["TZ"] = old
    with app:
        stamps = _stamps(start, dt.timedelta(minutes=30), 97)
        t = app.create_table({"t": stamps, "y": [25.0 + k for k in range(97)]}, name="Log")
        t.set_meta("t", mode="datetime")
        assert t.get_column("t") == stamps
        g = app.plot_xy(t, "t", ["y"], style="line")
        assert app.integrate_curve(graph=g, curve=0)["area"] == pytest.approx(146.0, abs=1e-6)
        ticks = app.call("graph.inspect", graph=g.name)["layers"][0]["axes"]["x"]
        hours = {x.split("\n")[-1] for x in ticks["tick_labels"] if x}
        assert len(hours) == 1, ticks["tick_labels"]
        if zone:  # 00:00 UTC is 19:00 in New York without daylight saving time
            assert hours == {"19:00"}


# --- texts and date/time columns ------------------------------------------------------------------


def test_new_values_keep_a_date_time_column(tg_app: tg.Session) -> None:
    app = tg_app
    old = _stamps(dt.datetime(2026, 1, 5), dt.timedelta(hours=1), 6)
    new = _stamps(dt.datetime(2026, 2, 5), dt.timedelta(hours=1), 4)
    t = app.create_table({"t": old, "y": [float(k) for k in range(6)]}, name="Keep")
    t.set_meta("t", mode="datetime")
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        t.set_column("t", new)
        assert _mode(app, t, "t") == "datetime"
        assert t.get_column("t") == new + [None, None]
        t.set_data_dict({"t": old, "y": [1.0] * 6})
        assert _mode(app, t, "t") == "datetime"
        assert t.get_column("t") == old
    with pytest.warns(UserWarning, match=UNREADABLE + r".*row 1 'soon'"):
        t.set_column("t", [new[0], "soon", new[2], None])
    assert t.get_column("t") == [new[0], None, new[2], None, None, None]
    # other texts are no dates: the column becomes text, nothing is lost, and the call says so
    with pytest.warns(UserWarning, match="date/time.*is a text column now"):
        t.set_column("t", ["A", "B", "3"])
    assert t.get_column("t")[:3] == ["A", "B", "3"]


def test_unreadable_texts_are_reported_by_a_type_change(tg_app: tg.Session) -> None:
    app = tg_app
    texts = ["23:59:00", "24:00:00", "25:30:00", "", "-"]
    t = app.create_table({"t": texts, "y": [1.0, 2, 3, 4, 5]}, name="Elapsed")
    match = r"Column 't': 2 value\(s\) could not be read as a date/time.*row 1 '24:00:00'"
    with pytest.warns(UserWarning, match=match):
        t.set_meta("t", mode="datetime")
    app.call("app.undo")
    assert [v or "" for v in t.get_column("t")] == texts
    with pytest.warns(UserWarning, match=match):
        t.set_column("t", texts, mode="datetime")
    with pytest.warns(UserWarning, match=r"Column 'm%2': 1 value\(s\) could not be read as a month"):
        app.create_table({"m%2": ["Jan", "xyz"]}, name="Months").set_meta(0, mode="month")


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

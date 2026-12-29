"""Regression tests for the import of text files and Excel sheets (review round 12)."""

from __future__ import annotations

from pathlib import Path
from typing import Any, List, Sequence, Tuple

import pytest

import torigraph as tg
from test_review_dates import _book

Cols = List[Tuple[str, str, List[Any]]]


def _csv(app: tg.Session, path: Path, text: str, **kw: Any) -> Cols:
    path.write_bytes(text.encode("utf-8"))
    table = app.import_csv(path, **kw)
    info = app.call("table.get_info", table=table.name)
    return [(c["name"], c["units"], table.get_column(c["index"])) for c in info["columns"]]


def _names(cols: Cols) -> List[Tuple[str, str]]:
    return [(name, units) for name, units, _ in cols]


CURVE = "".join(f"{k * 0.1:.1f},{k * 0.01:.2f},{k * 3.5:.1f}\n" for k in range(60))
FORCE = [k * 3.5 for k in range(60)]


# --- '#' ------------------------------------------------------------------------------------------


@pytest.mark.parametrize("sep", [",", "\t"])
@pytest.mark.parametrize(
    "labels", [["#A", "#B", "#C"], ["# 1", "# 2", "# 3"], ["#A-1", "T6", "#C-2"], ["#1", "#2", "#3"]]
)
def test_names_with_a_hash_survive_the_export(
    tg_app: tg.Session, tmp_path: Path, sep: str, labels: List[str]
) -> None:
    source = tg_app.create_table(data={"Sample": labels, "YS": [1.5, 2.5, 3.5]})
    path = tmp_path / "out.csv"
    source.export_csv(path, separator=sep)
    back = tg_app.import_csv(path)
    assert (back.get_column(0), back.get_column(1)) == (labels, [1.5, 2.5, 3.5])


# --- Excel sheets without names -------------------------------------------------------------------


@pytest.mark.parametrize(
    "rows",
    [
        [["Control", 1.2, 3.4], ["10 ppm H", 1.0, 2.5], ["50 ppm H", 0.8, 1.9]],
        [["As-quenched", 120, 130, 145], ["T6", 150, 152, 160], ["T73 (over-aged)", 140, 143, 150]],
        [["ref", 1000], ["s1", 3], ["s2", 4]],
        [["ID1", 10, 20, 30], ["B-7", 11, 21, 31], ["c", 12, 22, 32]],
    ],
)
def test_first_record_of_an_excel_sheet_is_kept(
    tg_app: tg.Session, tmp_path: Path, rows: Sequence[Sequence[Any]]
) -> None:
    (table,) = tg_app.import_xlsx(_book(tmp_path / "a.xlsx", rows))
    assert [table.get_column(c) for c in range(len(rows[0]))] == [list(c) for c in zip(*rows)]


def test_excel_names_with_numbers_are_reported(tg_app: tg.Session, tmp_path: Path) -> None:
    rows = [["Alloy", 2020, 2021], ["Al", 3, 4], ["Cu", 5, 6]]
    with pytest.warns(UserWarning, match="a row with numbers was taken as the column names"):
        (table,) = tg_app.import_xlsx(_book(tmp_path / "a.xlsx", rows))
    assert table.get_column(1) == [3, 5]


# --- dates ----------------------------------------------------------------------------------------


@pytest.mark.parametrize(
    "texts, want",
    [
        (["03/04/2026", "03/13/2026"], ["2026-03-04", "2026-03-13"]),
        (["3-4-2026 10:30", "3-13-2026 11:00"], ["2026-03-04 10:30", "2026-03-13 11:00"]),
        # day first is proven, or nothing is: as before
        (["03/04/2026", "13/04/2026"], ["2026-04-03", "2026-04-13"]),
        (["03/04/2026", "05/06/2026"], ["2026-04-03", "2026-06-05"]),
        (["13/04/2026", "03/04/2026", "04/05/2026"], ["2026-04-13", "2026-04-03", "2026-05-04"]),
    ],
)
def test_month_first_dates_are_read_in_one_order(
    tg_app: tg.Session, texts: List[str], want: List[str]
) -> None:
    table = tg_app.create_table(data={"d": texts})
    table.set_meta("d", mode="datetime")
    got = [str(v).replace("T", " ") for v in table.get_column("d")]
    assert [g[: len(w)] for g, w in zip(got, want)] == want

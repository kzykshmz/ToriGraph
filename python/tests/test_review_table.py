"""Regression tests of the review: worksheets, formulas and tabular import over JSON-RPC."""
from __future__ import annotations

from pathlib import Path

import pytest


@pytest.mark.parametrize(
    "text, expected",
    [
        ("disp,load\nnan,nan\n1.0,2.0\n", {"disp": [None, 1], "load": [None, 2]}),
        (
            "a,b,c\nNaN,NaN,NaN\nNaN,NaN,1\n1,2,3\n4,5,6\n",
            {"a": [None, None, 1, 4], "b": [None, None, 2, 5], "c": [None, 1, 3, 6]},
        ),
        ("a,b\n,\n2,3\n4,5\n", {"a": [None, 2, 4], "b": [None, 3, 5]}),
        ("a,b\nN/A,N/A\nNaN,NaN\n2,3\n4,5\n", {"a": [None, None, 2, 4], "b": [None, None, 3, 5]}),
        ("a b\nNaN NaN\n2 3\n4 5\n", {"a": [None, 2, 4], "b": [None, 3, 5]}),
    ],
)
@pytest.mark.parametrize("header", [None, True])
def test_import_csv_keeps_header_above_missing_rows(tg_app, tmp_path: Path, text, expected, header):
    p = tmp_path / "missing.csv"
    p.write_text(text, encoding="utf-8")
    t = tg_app.import_csv(str(p), header=header)
    assert t.get_data_dict() == expected
    assert [c["units"] for c in t.info()["columns"]] == [""] * len(expected)


@pytest.mark.parametrize("header", [None, True])
def test_import_csv_unit_row_above_a_missing_row(tg_app, tmp_path: Path, header):
    p = tmp_path / "units.csv"
    p.write_text("Time,Load\ns,N\nNaN,NaN\n0,1\n1,2\n", encoding="utf-8")
    t = tg_app.import_csv(str(p), header=header)
    assert t.get_data_dict() == {"Time": [None, 0, 1], "Load": [None, 1, 2]}
    assert [c["units"] for c in t.info()["columns"]] == ["s", "N"]


def test_import_csv_dash_row_is_a_unit_row(tg_app, tmp_path: Path):
    p = tmp_path / "ratio.csv"
    p.write_text("Ratio,Eff\n-,-\n1,2\n2,3\n", encoding="utf-8")
    t = tg_app.import_csv(str(p))
    assert t.get_data_dict() == {"Ratio": [1, 2], "Eff": [2, 3]}
    assert [c["units"] for c in t.info()["columns"]] == ["-", "-"]


def test_import_csv_headerless_file_starting_with_missing_row(tg_app, tmp_path: Path):
    p = tmp_path / "headerless.csv"
    p.write_text("nan,nan\n1,2\n3,4\n", encoding="utf-8")
    t = tg_app.import_csv(str(p))
    assert list(t.get_data_dict().values()) == [[None, 1, 3], [None, 2, 4]]


def test_import_csv_header_that_reads_like_a_missing_value(tg_app, tmp_path: Path):
    p = tmp_path / "sodium.csv"
    p.write_text("Na\n1\n2\n", encoding="utf-8")
    assert tg_app.import_csv(str(p)).get_data_dict() == {"Na": [1, 2]}


@pytest.mark.parametrize("token", ["NaN", "N/A", "#N/A"])
def test_import_xlsx_keeps_header_above_missing_rows(tg_app, tmp_path: Path, token):
    openpyxl = pytest.importorskip("openpyxl")
    wb = openpyxl.Workbook()
    for row in (["a", "b"], [token, token], [2, 3], [4, 5]):
        wb.active.append(row)
    p = tmp_path / "missing.xlsx"
    wb.save(p)
    (t,) = tg_app.import_xlsx(str(p))
    assert t.get_data_dict() == {"a": [None, 2, 4], "b": [None, 3, 5]}
    assert [c["units"] for c in t.info()["columns"]] == ["", ""]


def test_paste_tsv_keeps_missing_first_row(tg_app):
    t = tg_app.paste_tsv("a\tb\nNaN\tNaN\n1\t2\n")
    assert (t.get_column("a")[:3], t.get_column("b")[:3]) == ([None, 1, None], [None, 2, None])

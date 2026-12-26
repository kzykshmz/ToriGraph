"""Regression tests of the review: worksheets, formulas and tabular import over JSON-RPC."""
from __future__ import annotations

from pathlib import Path

import pytest


def _names(table):
    return [c["name"] for c in table.info()["columns"]]


@pytest.mark.parametrize("key", ["col_names", "columns"])
def test_create_table_names_equal_to_default_letters(tg_app, key):
    # the names were given one after the other: "B" was still the default name of column 2
    assert _names(tg_app.create_table(2, 2, **{key: ["B", "A"]})) == ["B", "A"]
    assert _names(tg_app.create_table(2, 3, **{key: ["C", "A", "B"]})) == ["C", "A", "B"]
    assert _names(tg_app.create_table(2, 3, **{key: ["C"]}))[:2] == ["C", "B"]


def test_table_create_columns_metadata_names(tg_app):
    res = tg_app.call(
        "table.create", rows=2, cols=2, columns=[{"name": "B", "units": "mm"}, {"name": "A"}]
    )
    assert [(c["name"], c["units"]) for c in res["columns"]] == [("B", "mm"), ("A", "")]


def test_tabular_data_keeps_names_and_order(tg_app):
    data = {"C": [1, 2], "A": [3, 4], "B": [5, 6]}
    assert tg_app.create_table(data=data).get_data_dict() == data
    res = tg_app.call(
        "table.set_data_dict", table="SwapDict", name="SwapDict", data=data, column_order=["C", "A", "B"]
    )
    assert [c["name"] for c in res["columns"]] == ["C", "A", "B"]
    assert tg_app.table(res["name"]).get_data_dict() == data


def test_set_data_dict_new_columns_named_like_default_letters(tg_app):
    t = tg_app.create_table(2, 2)  # A, B; the new columns 3 and 4 start as C, D
    tg_app.call(
        "table.set_data_dict",
        table=t.name,
        data={"A": [1, 2], "D": [3, 4], "C": [5, 6]},
        column_order=["A", "D", "C"],
    )
    assert _names(t) == ["A", "B", "D", "C"]
    assert (t.get_column("D"), t.get_column("C")) == ([3, 4], [5, 6])


def test_dataframe_columns_named_like_default_letters(tg_app):
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame({"C": [1, 2], "A": [3, 4], "B": [5, 6]})
    t = tg_app.create_table(df)
    assert _names(t) == ["C", "A", "B"]
    assert t.to_dataframe().to_dict("list") == df.to_dict("list")


def test_booleans_are_stored_as_numbers(tg_app):
    t = tg_app.create_table({"ok": [True, 1.5, False, None], "y": [1, 2, 3, 4]})
    assert t.get_column("ok") == [1, 1.5, 0, None]
    tg_app.call("table.set_column_data", table=t.name, col="y", data=[True, False, True, False])
    assert t.get_column("y") == [1, 0, 1, 0]


def test_booleans_in_a_text_column(tg_app):
    t = tg_app.create_table({"note": ["x", True, "z"]})
    assert t.get_column("note") == ["x", "true", "z"]


def test_boolean_dataframe_and_matrix(tg_app):
    pd = pytest.importorskip("pandas")
    t = tg_app.create_table(pd.DataFrame({"x": [1, 2], "ok": [True, False]}))
    assert t.get_column("ok") == [1, 0]
    m = tg_app.call("matrix.create", rows=2, cols=2)
    tg_app.call("matrix.set_data", matrix=m["name"], data=[[True, False], [False, True]])
    assert tg_app.call("matrix.get_data", matrix=m["name"])["data"] == [[1, 0], [0, 1]]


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


def test_pareto_table_keeps_the_column_name(tg_app):
    t = tg_app.create_table({"X": ["p", "q", "r"], "C": [3, 9, 5]})
    before = {w["name"] for w in tg_app.list_windows()}
    tg_app.plot_pareto(t, value_col="C", category_col="X")
    new = [w["name"] for w in tg_app.list_windows() if w["name"] not in before]
    pareto = [n for n in new if n.startswith(t.name + "Pareto")]
    assert len(pareto) == 1
    assert _names(tg_app.table(pareto[0])) == ["Rank", "C", "Cumulative_Pct", "Category"]

"""Regression tests of the review: worksheets, formulas and tabular import over JSON-RPC."""
from __future__ import annotations

import warnings
from datetime import date, datetime
from pathlib import Path

import pytest

import torigraph as tg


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
    # Without a name the text goes into the active worksheet, whichever test left one behind.
    t = tg_app.paste_tsv("a\tb\nNaN\tNaN\n1\t2\n", name="Pasted")
    assert (t.get_column("a")[:2], t.get_column("b")[:2]) == ([None, 1], [None, 2])


def test_pareto_table_keeps_the_column_name(tg_app):
    t = tg_app.create_table({"X": ["p", "q", "r"], "C": [3, 9, 5]})
    before = {w["name"] for w in tg_app.list_windows()}
    tg_app.plot_pareto(t, value_col="C", category_col="X")
    new = [w["name"] for w in tg_app.list_windows() if w["name"] not in before]
    pareto = [n for n in new if n.startswith(t.name + "Pareto")]
    assert len(pareto) == 1
    assert _names(tg_app.table(pareto[0])) == ["Rank", "C", "Cumulative_Pct", "Category"]


def _table_state(t):
    # values as {name: [...]}, blanks and missing-value words as None
    missing = {"", "N/A", "NaN", "-"}
    data = {
        k: [None if v is None or (isinstance(v, str) and v in missing) else v for v in col]
        for k, col in t.get_data_dict().items()
    }
    return data, [c["units"] for c in t.info()["columns"]]


_LABEL_ONLY_FIRST_ROW = [
    ("試料,YS,UTS\nA1,,\nA2,300,350\nA3,310,355\n", ["A1", "A2", "A3"], [None, 300, 310]),
    ("sample,Hv,YS\nA1,N/A,N/A\nB0,120,300\nB1,121,301\n", ["A1", "B0", "B1"], [None, 120, 121]),
    ("date,diff\n2024-01-01,\n2024-01-02,0\n2024-01-03,1\n",
     ["2024-01-01", "2024-01-02", "2024-01-03"], [None, 0, 1]),
    ("時刻,温度\n12:48:12,-\n12:48:22,-\n12:48:32,11.5\n12:48:42,12\n",
     ["12:48:12", "12:48:22", "12:48:32", "12:48:42"], [None, None, 11.5, 12]),
]


@pytest.mark.parametrize("text, first, second", _LABEL_ONLY_FIRST_ROW)
@pytest.mark.parametrize("route", ["csv", "csv_header", "paste"])
def test_first_row_with_only_a_label_is_data(tg_app, tmp_path: Path, text, first, second, route):
    if route == "paste":
        t = tg_app.paste_tsv(text.replace(",", "\t"), table=tg_app.create_table(1, 1))
    else:
        p = tmp_path / "label.csv"
        p.write_text(text, encoding="utf-8")
        t = tg_app.import_csv(str(p), header=True if route == "csv_header" else None)
    data, units = _table_state(t)
    assert list(data) == text.splitlines()[0].split(",")
    assert [str(v) for v in list(data.values())[0]] == first
    assert list(data.values())[1] == second
    assert units == [""] * len(data)


def test_exported_table_with_missing_first_record_comes_back(tg_app, tmp_path: Path):
    t = tg_app.create_table({"id": ["a", "b", "c"], "v": [None, 2, 3]})
    p = tmp_path / "roundtrip.csv"
    t.export_csv(str(p))
    data, _ = _table_state(tg_app.import_csv(str(p)))
    assert data == {"id": ["a", "b", "c"], "v": [None, 2, 3]}


@pytest.mark.parametrize("header", [None, True])
def test_import_csv_names_units_and_comments_rows(tg_app, tmp_path: Path, header):
    p = tmp_path / "origin.csv"
    p.write_text("Strain,Stress\n%,MPa\nspecimen 1,Load cell\n0.0,0.0\n0.1,2.5\n", encoding="utf-8")
    t = tg_app.import_csv(str(p), header=header)
    assert t.get_data_dict() == {"Strain": [0, 0.1], "Stress": [0, 2.5]}
    cols = t.info()["columns"]
    assert [c["units"] for c in cols] == ["%", "MPa"]
    assert [c["comment"] for c in cols] == ["specimen 1", "Load cell"]


def test_import_csv_unit_words_outside_the_dictionary(tg_app, tmp_path: Path):
    p = tmp_path / "words.csv"
    p.write_text("時間,温度\n秒,度\n0,20\n1,21\n", encoding="utf-8")
    data, units = _table_state(tg_app.import_csv(str(p)))
    assert (data, units) == ({"時間": [0, 1], "温度": [20, 21]}, ["秒", "度"])


def test_import_csv_tab_separated_with_blanks_in_cells(tg_app, tmp_path: Path):
    src = tg_app.create_table({"Specimen": ["Al 1", "Al 2", "Al 3"], "YS": [1.5, 2, 3], "UTS": [2.5, 3, 4]})
    p = tmp_path / "tab.txt"
    src.export_csv(str(p), separator="\t")
    assert tg_app.import_csv(str(p)).get_data_dict() == src.get_data_dict()


@pytest.mark.parametrize("ext", ["csv", "dat"])
def test_space_separated_export_keeps_empty_cells_in_their_column(tg_app, tmp_path: Path, ext):
    t = tg_app.create_table(
        {"x": [1, 2, 3], "y": [None, 5, 6], "note": ["a", "", "c d"], "z": [7, 8, None]}
    )
    p = tmp_path / f"space.{ext}"
    t.export_csv(str(p), separator=" ")
    data, _ = _table_state(tg_app.import_csv(str(p), separator=" "))
    assert data == {"x": [1, 2, 3], "y": [None, 5, 6], "note": ["a", None, "c d"], "z": [7, 8, None]}


def test_import_csv_decimal_commas_between_tabs_are_not_cut(tg_app, tmp_path: Path):
    rows = [f"{i},5\t{10 * i},25\t{i},75" for i in range(12)]
    p = tmp_path / "comma.txt"
    p.write_text("x\ty\tz\n0,0\t\t\n" + "\n".join(rows) + "\n", encoding="utf-8")
    t = tg_app.import_csv(str(p))
    assert _names(t) == ["x", "y", "z"]
    assert t.get_column("y")[:3] == ["", "0,25", "10,25"]


@pytest.mark.parametrize("ext", ["csv", "xlsx"])
@pytest.mark.parametrize("units", [False, True])
def test_first_record_with_a_word_for_its_number_is_data(tg_app, tmp_path: Path, ext, units):
    # "A1,broken" above "A2,300" was read as the names (xlsx) or, below units, as the comments
    rows = [["Specimen", "YS"], *([["", "MPa"]] if units else []), ["A1", "broken"], ["A2", 300], ["A3", 310]]
    p = tmp_path / f"record.{ext}"
    if ext == "csv":
        p.write_text("\n".join(",".join(map(str, r)) for r in rows) + "\n", encoding="utf-8")
        t = tg_app.import_csv(str(p))
    else:
        openpyxl = pytest.importorskip("openpyxl")
        wb = openpyxl.Workbook()
        for r in rows:
            wb.active.append([c if c != "" else None for c in r])
        wb.save(p)
        (t,) = tg_app.import_xlsx(str(p))
    assert _names(t) == ["Specimen", "YS"]
    assert t.get_column("Specimen") == ["A1", "A2", "A3"]
    assert [str(v) for v in t.get_column("YS")] == ["broken", "300", "310"]
    cols = t.info()["columns"]
    assert cols[1]["units"] == ("MPa" if units else "")
    assert [c["comment"] for c in cols] == ["", ""]


def _codes(graph):
    return [w["code"] for w in graph.diagnose_layout()]


def test_slanted_tick_labels_collide_only_when_they_touch(tg_app):
    names = ["Porosity", "Inclusion", "Hot crack", "Lack of fusion", "Undercut"]
    t = tg_app.create_table({"Defect": names, "Count": [68, 42, 31, 19, 7]})
    g = tg_app.plot_pareto(t, category_col="Defect", value_col="Count")
    g.isij_style()
    g.set_page_size(120, 95, "mm")
    # -35 degrees: the boxes around the labels overlap, the labels do not
    assert "TICK_LABEL_COLLISION" not in _codes(g)
    g.set_axis("x", tick_font_size=40)
    assert "TICK_LABEL_COLLISION" in _codes(g)


def test_callout_blank_padding_does_not_cover_data(tg_app):
    t = tg_app.create_table({"x": [0, 60, 60, 60, 100], "y": [0, 0, 90, 0, 0]})
    g = tg_app.plot_xy(t, "x", "y", style="line")
    g.isij_style()
    g.set_axis("x", min=0, max=100)
    g.set_axis("y", min=0, max=100)
    g.add_text("(220)", x=20, y=50, frame=False, font_size=8)
    layer = g.inspect(include_ticks=True, diagnose=True)["layers"][0]
    x0, _, w, _ = layer["canvas_rect_px"]
    (box,) = [m["bbox_px"] for m in layer["text_markers"] if m["text"] == "(220)"]
    g.remove_marker(kind="text", clear_all=True)
    width = 100.0 * box[2] / w
    # the line at x = 60 runs through the last tenth of the box, right of the text
    g.add_text("(220)", x=60 - 0.92 * width, y=50, frame=False, font_size=8)
    assert "CALLOUT_OVERLAPS_DATA" not in _codes(g)
    g.remove_marker(kind="text", clear_all=True)
    g.add_text("(220)", x=60 - 0.5 * width, y=50, frame=False, font_size=8)
    assert "CALLOUT_OVERLAPS_DATA" in _codes(g)


def test_pie_legend_fits_into_the_canvas(tg_app):
    t = tg_app.create_table(
        {"Defect": ["Porosity", "Inclusion", "Lack of fusion", "Hot crack"], "Share": [44, 29, 17, 10]}
    )
    g = tg_app.plot_pie(t, "Share", label_col="Defect")
    layer = g.inspect(include_ticks=False, diagnose=True)["layers"][0]
    x0, _, w, _ = layer["canvas_rect_px"]
    lx, _, lw, _ = layer["legend"]["bbox_px"]
    assert lx >= x0 and lx + lw - 20 <= x0 + w  # the box ends in 20 px of blank space


@pytest.mark.parametrize(
    "names",
    [
        ["Time", "Stress ", "Temp"],
        [" Strain", "Stress "],
        ["A", "A ", " A"],
        ["ひずみ\n(%)", "応力\n(MPa)", "温度\t(K)"],
        ["X", " ", "Y"],
        ["", "B", "C"],
    ],
)
def test_column_names_with_spaces_and_line_breaks(tg_app, names):
    # the data went to an extra last column, and the names given were not found again
    data = {n: [10.0 * i + 1, 10.0 * i + 2, 10.0 * i + 5] for i, n in enumerate(names)}
    t = tg_app.create_table(data)
    clean = [n.replace("\n", "").replace("\t", "") or "A" for n in names]
    assert _names(t) == clean
    assert t.get_data_dict() == dict(zip(clean, data.values()))
    for i, n in enumerate(names):
        assert t.get_column(i) == data[n]
        if n:
            assert t.get_column(n) == data[n]
    if all(names):  # written again: the same columns
        t.set_data_dict({n: v[::-1] for n, v in data.items()})
        assert _names(t) == clean
        t.set_data_dict(data)
        g = tg_app.plot_xy(t, names[0], names[1])
        curve = g.info()["layers"][0]["curves"][0]
        assert (curve["points"], curve["y_min"], curve["y_max"]) == (3, 11, 15)


def test_names_equal_without_the_line_break_keep_their_columns(tg_app):
    data = {"応力\n(MPa)": [1, 2], "ひずみ": [3, 4], "応力(MPa)": [5, 6], "T": [7, 8]}
    t = tg_app.create_table(data)
    assert _names(t) == ["応力(MPa)", "ひずみ", "応力(MPa) 1", "T"]
    assert list(t.get_data_dict().values()) == list(data.values())


def test_column_with_a_space_at_the_end_is_found_without_it(tg_app):
    t = tg_app.create_table({"x": [1, 2], "Stress ": [3, 4], "2 ": [5, 6]})
    assert t.get_column("Stress") == [3, 4]
    assert t.get_column("stress") == [3, 4]
    assert t.get_column("2") == [5, 6]  # the label, not the position
    t.set_data_dict({"x": [1, 2], "": [7, 8]})
    assert t.get_column("Stress") == [3, 4]  # data are not overwritten by a nameless key


def test_curve_of_a_column_with_a_space_at_the_end_survives_saving(tg_app, tmp_path):
    t = tg_app.create_table({"Strain ": [0, 1, 2], "Stress ": [5, 6, 8]})
    g = tg_app.plot_xy(t, "Strain ", "Stress ")
    path = tmp_path / "space.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path))
    assert _names(tg_app.table(t.name)) == ["Strain ", "Stress "]
    curve = tg_app.graph(g.name).info()["layers"][0]["curves"][0]
    assert (curve["points"], curve["y_max"]) == (3, 8)


def test_rename_to_the_name_without_the_line_break(tg_app):
    t = tg_app.create_table({"x": [1, 2], "応力(MPa)": [3, 4]})
    t.set_meta(1, name="応力\n(MPa)", units="MPa")
    assert _names(t) == ["x", "応力(MPa)"]


@pytest.mark.parametrize("style", ["scatter", "trajectory", "bars", "ribbon"])
def test_script_of_a_3d_table_plot_uses_its_columns_and_style(tg_app, style):
    # the script always plotted the first three columns as a scatter plot
    t = tg_app.create_table(
        {"id": ["a", "b", "c", "d"], "z": [9, 8, 6, 1], "n": [0, 0, 0, 0], "x": [1, 2, 3, 5], "y": [4, 5, 7, 6]}
    )
    y_col = "x" if style == "ribbon" else "y"  # a ribbon has no Y data
    g = tg_app.plot_3d_xyz(t, "x", y_col, "z", style=style)
    before = {w["name"] for w in tg_app.list_windows()}
    exec(compile(g.to_python_script(standalone=False), "<to_python>", "exec"), {"app": tg_app})
    (name,) = [w["name"] for w in tg_app.list_windows() if w["name"] not in before and w["type"] == "Graph3D"]
    ranges = [f"{a}_{end}" for a in "xyz" for end in ("min", "max")]
    old, new = g.info(), tg_app.graph(name).info()
    assert [new[k] for k in ranges] == [old[k] for k in ranges]
    assert f"style='{style}'" in g.to_python()["code"]
    assert f"style='{style}'" in tg_app.graph(name).to_python()["code"]


@pytest.mark.parametrize("style", ["surface", "wireframe", "hidden_line", "bars", "scatter"])
def test_script_of_a_3d_matrix_plot_uses_its_style(tg_app, style):
    g = tg_app.plot_3d_matrix(tg_app.create_matrix(data=[[1, 2, 3], [2, 4, 1]]), style=style)
    assert f"style='{style}'" in g.to_python()["code"]


def test_label_designation_is_the_label_role(tg_app, tmp_path):
    def role(table, col="n"):
        return table.get_meta(col)["plot_designation"]

    t = tg_app.create_table({"x": [1, 2], "y": [3, 4], "n": [5, 6]}, designations=["X", "Y", "Label"])
    t.add_column("m", plot_designation="label", data=["p", "q"])
    assert (role(t), role(t, "m"), t.get_column("n")) == ("Label", "Label", ["5", "6"])
    path = tmp_path / "label.sciprj"
    tg_app.save_project(str(path))
    assert path.read_text(encoding="utf-8").count('label_role="1"') == 2
    g = tg_app.plot_xy(t, "x", "y")
    before = {w["name"] for w in tg_app.list_windows()}
    exec(compile(g.to_python_script(standalone=False), "<to_python>", "exec"), {"app": tg_app})
    (copy,) = [w["name"] for w in tg_app.list_windows() if w["name"] not in before and w["type"] == "Table"]
    assert role(tg_app.table(copy)) == "Label"
    for other in ("None", "Y"):  # any other designation ends it, Undo brings it back
        t.set_meta("n", plot_designation=other)
        assert role(t) == other
        t.undo()
        assert role(t) == "Label"


def test_keys_equal_after_cleaning_find_their_columns_again(tg_app):
    # the second of the two got a new column each time the dict was written
    data = {"応力\n(MPa)": [1, 2], "ひずみ": [3, 4], "応力(MPa)": [5, 6]}
    t = tg_app.create_table(data)
    names = _names(t)
    for _ in range(2):
        data = {k: [v + 10 for v in col] for k, col in data.items()}
        t.set_data_dict(data)
        assert _names(t) == names
        assert list(t.get_data_dict().values()) == list(data.values())


@pytest.mark.parametrize("shape", [[[1, 2, 3]], [[1], [2], [3]], [[5]]])
def test_empty_3d_plot_of_a_matrix_warns(tg_app, shape):
    m = tg_app.create_matrix(data=shape)
    with pytest.warns(UserWarning, match="at least 2 rows and 2 columns"):
        tg_app.plot_3d_matrix(m)


def test_empty_3d_plot_of_a_table_warns(tg_app):
    t = tg_app.create_table({"x": [1, None], "y": [2, 3], "z": [3, 4]})
    with pytest.warns(UserWarning, match="empty.*ribbon"):
        tg_app.plot_3d_xyz(t, "x", "x", "z", style="ribbon")
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        tg_app.plot_3d_xyz(t, "x", "y", "z")
        tg_app.plot_3d_matrix(tg_app.create_matrix(data=[[1, 2], [3, 4]]))
    t = tg_app.create_table({"x": [1, None], "y": [None, 3], "z": [3, 4]})
    with pytest.warns(UserWarning, match="empty.*X, Y and Z"):
        tg_app.plot_3d_xyz(t, "x", "y", "z")


@pytest.mark.parametrize(
    "dates",
    [
        [datetime(2026, 3, 1), datetime(2026, 3, 2), None, datetime(2026, 3, 9)],
        [date(2026, 3, 1), date(2026, 3, 2), date(2026, 3, 9), None],
        ["2026/3/1 9:00", "2026/3/2 9:00", "", "2026/3/9 9:00"],
    ],
)
def test_dates_stored_as_text_on_the_x_axis_warn(tg_app, dates):
    # the points stand at 1, 2, 3, ... whatever the time between them
    data = {"t": dates, "y": [1, 2, 3, 4], "y2": [4, 3, 2, 1]}
    t = tg_app.create_table(data)
    g = tg_app.plot_xy(tg_app.create_table({"x": [1, 2], "y": [1, 2]}), "x", "y")
    calls = [
        lambda: tg_app.plot_xy(t, "t", "y"),
        lambda: tg_app.plot_xy(data, "t", "y"),
        lambda: tg_app.plot_xy(x=dates, y=[1, 2, 3, 4]),
        lambda: tg_app.plot_double_y(t, "t", "y", "y2"),
        lambda: tg_app.plot_waterfall(t, "t", ["y", "y2"]),
        lambda: g.add_curve(t, "y", x_col="t"),
    ]
    for call in calls:
        with pytest.warns(UserWarning, match="dates stored as text.*mode='datetime'"):
            call()
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        tg_app.plot_bars(t, "t", "y")  # one bar per category
        t.set_meta("t", mode="datetime")
        curve = tg_app.plot_xy(t, "t", "y").info()["layers"][0]["curves"][0]
    assert curve["x_max"] - curve["x_min"] == 8


def test_text_labels_on_the_x_axis_do_not_warn(tg_app):
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        for labels in (["A1", "A2"], ["2026-03-01", "blank"], ["2024-7075-1", "2024-7075-2"]):
            tg_app.plot_xy({"t": labels, "y": [1, 2]}, "t", "y")


@pytest.mark.parametrize(
    "method, params",
    [
        ("plot.xy", {"x_col": "B", "y_cols": ["E"]}),
        ("plot.xy", {"x_col": "B", "y_cols": ["A", "nope"]}),
        ("plot.stacked_bars", {"x_col": "B", "y_cols": ["A", "nope"]}),
        ("plot.double_y", {"x_col": "B", "y_left_col": "A", "y_right_col": "E"}),
        ("plot.waterfall", {"x_col": "B", "y_cols": ["E"]}),
    ],
)
def test_rejected_plot_leaves_the_designations(tg_app, method, params):
    t = tg_app.create_table({"A": [1, 2], "B": [3, 4], "E": [None, None]})
    t.set_meta("E", plot_designation="none")
    before = [t.get_meta(c)["plot_designation"] for c in "ABE"]
    with pytest.raises(tg.RpcError):
        tg_app.call(method, table=t.name, **params)
    assert [t.get_meta(c)["plot_designation"] for c in "ABE"] == before
    tg_app.call("plot.xy", table=t.name, x_col="B", y_cols=["A"])  # an accepted one sets them
    assert [t.get_meta(c)["plot_designation"] for c in "AB"] == ["Y", "X"]


def _sum_table(app):
    t = app.create_table({"A": [1, 2, 3, 4, 5], "Sum": [0] * 5, "E": [0] * 5})
    t.set_formula("Sum", 'if(i==1, col("A"), cell("Sum", i-1) + col("A"))')
    t.set_formula("E", 'col("Sum")*10')
    return t


def test_value_in_a_running_sum_reaches_the_rows_below(tg_app):
    t = _sum_table(tg_app)
    t.set_cell(1, "Sum", 100)
    assert t.get_column("Sum") == [1, 100, 103, 107, 112]
    assert t.get_column("E") == [10, 1000, 1030, 1070, 1120]
    t = _sum_table(tg_app)
    tg_app.call(
        "table.paste_tsv", table=t.name, text="100\n200", start_row=1, start_col=1, header=False
    )
    assert t.get_column("Sum") == [1, 100, 200, 204, 209]
    assert t.get_column("E") == [10, 1000, 2000, 2040, 2090]


def test_failing_formula_leaves_the_entered_values(tg_app):
    t = tg_app.create_table({"A": [1, 2, 3], "B": [4, 5, 6], "C": [0, 0, 0]})
    t.set_formula("C", 'col("A")+col("B")')
    t.set_cell(1, "C", -1)
    tg_app.call("table.remove_column", table=t.name, col="A")
    assert t.get_column("C") == [None, -1, None]
    t.set_cell(0, "B", 9)
    assert t.get_column("C") == [None, -1, None]


def test_converted_column_loses_its_formula(tg_app):
    t = tg_app.create_table({"tt": [20, 30, 40], "d": [0, 0, 0]})
    t.set_formula("d", 'col("tt")*2')
    tg_app.call("curvemath.bragg_convert", table=t.name, col="tt", out_col="d", mode="2theta_to_d")
    spacing = t.get_column("d")
    t.set_cell(2, "tt", 50)
    assert t.get_column("d") == spacing


def test_pasted_ras_data_replace_a_formula(tg_app):
    ras = (
        "*RAS_DATA_START\n*RAS_INT_START\n10.0 100.0 1.0\n10.1 110.0 1.0\n10.2 120.0 1.0\n"
        "*RAS_INT_END\n*RAS_DATA_END\n"
    )
    t = tg_app.create_table({"A": [1, 2, 3], "B": [0, 0, 0], "C": [7, 8, 9]})
    t.set_formula("B", 'col("C")*2')
    tg_app.call("table.paste_tsv", table=t.name, text=ras)
    names = _names(t)
    pasted = t.get_column(names[1])
    assert pasted[0] == 100
    tg_app.call("table.recalculate", table=t.name)
    assert t.get_column(names[1]) == pasted


@pytest.mark.parametrize(
    "text, header, start_row, expected",
    [
        ("5\t6\n7\t8", None, 0, {"x": [5, 7, 3], "y": [6, 8, 6]}),
        ("5,6\n7,8", None, 0, {"x": [5, 7, 3], "y": [6, 8, 6]}),
        ("nan\t6\n7\t8", None, 0, {"x": [None, 7, 3], "y": [6, 8, 6]}),
        ("9", None, 0, {"x": [9, 2, 3], "y": [4, 5, 6]}),
        ("5\t6\n7\t8", False, 0, {"x": [5, 7, 3], "y": [6, 8, 6]}),
        ("5\t6\n7\t8", None, 1, {"x": [1, 5, 7], "y": [4, 6, 8]}),
        # names, also with a number among them, and numbers that are asked for as names
        ("p\t2024\n7\t8", None, 0, {"p": [7, 2, 3], "2024": [8, 5, 6]}),
        ("5\t6\n7\t8", True, 0, {"5": [7, 2, 3], "6": [8, 5, 6]}),
    ],
)
def test_paste_tsv_keeps_a_first_row_of_numbers(tg_app, text, header, start_row, expected):
    t = tg_app.create_table({"x": [1, 2, 3], "y": [4, 5, 6]})
    t.paste_tsv(text, header=header, start_row=start_row)
    assert t.get_data_dict() == expected


def test_paste_tsv_into_a_new_table_reads_rows_as_import_csv(tg_app, tmp_path):
    for i, text in enumerate(
        ["5,6\n7,8\n9,10", "2024-01-01 00:00:00,1.5\n2024-01-01 00:10:00,2.5", "a,b\n1,2"]
    ):
        path = tmp_path / f"paste{i}.csv"
        path.write_text(text, encoding="utf-8")
        pasted = tg_app.paste_tsv(text, name=f"PastedNumbers{i}")
        assert pasted.get_data_dict() == tg_app.import_csv(str(path)).get_data_dict()

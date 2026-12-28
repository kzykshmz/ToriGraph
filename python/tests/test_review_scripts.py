"""Regression tests for the reproducing Python scripts (graph.to_python_script, review round 8).

Every test runs the script it got in an empty project and compares what came out.
"""

from __future__ import annotations

import math
import re
from pathlib import Path
from typing import Any, Callable, Dict, Iterator, List, Tuple

import pytest

import torigraph as tg

X = [float(i) for i in range(1, 11)]
MODES = ["inline", "csv"]


@pytest.fixture(scope="module")
def module_app(torigraph_exe: Path) -> Iterator[tg.Session]:
    """A session of its own: the tests replace the project."""
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        yield app


@pytest.fixture()
def app(module_app: tg.Session) -> tg.Session:
    module_app.new_project(force=True)
    module_app.set_recalc_mode("auto")
    return module_app


def _state(app: tg.Session, graph: str) -> Dict[str, Any]:
    """Data, column names and units of the worksheets; titles, limits and curves of the graph."""
    tables, columns, matrices = {}, {}, {}
    for w in app.list_windows("table"):
        t = app.table(w["name"])
        tables[t.name] = t.get_data_dict()
        columns[t.name] = [
            (c["name"], c["units"], c["long_name"], c["mode"], c["formula"], c["plot_designation"])
            for c in t.info()["columns"]
        ]
    for w in app.list_windows("matrix"):
        matrices[w["name"]] = app.call("matrix.get_data", matrix=w["name"])["data"]
    layers = []
    for layer in app.call("graph.inspect", graph=graph)["layers"]:
        axes = {
            name: (a["min"], a["max"], a["title"], a["scale"], a["inverted"], a["tick_labels"])
            for name, a in layer["axes"].items()
            if a["enabled"]
        }
        layers.append((layer["title"], axes))
    curves = [
        (c.get("title"), c.get("points"))
        for c in app.call("graph.get_info", graph=graph).get("curves", [])
    ]
    return {
        "tables": tables,
        "columns": columns,
        "matrices": matrices,
        "layers": layers,
        "curves": curves,
    }


def _replay(
    app: tg.Session, graph: tg.GraphProxy, tmp_path: Path, mode: str = "inline"
) -> Tuple[Dict[str, Any], Dict[str, Any], List[str]]:
    """The state before, the state after the script ran in an empty project, and its notes."""
    name = graph.name
    before = _state(app, name)
    path = tmp_path / "redraw.py"
    graph.to_python_script(str(path), standalone=False, embed_data=mode)
    code = path.read_text(encoding="utf-8")
    app.new_project(force=True)
    exec(compile(code, str(path), "exec"), {"app": app, "__file__": str(path)})
    notes = [ln for ln in code.splitlines() if ln.startswith("# Not reproduced")]
    return before, _state(app, name), notes


# --- formula columns (R8-links-7, R8-links-8) -----------------------------------------------------


@pytest.mark.parametrize("mode", MODES)
@pytest.mark.parametrize("row", [0, 3])
def test_typed_values_of_a_formula_column_survive(
    app: tg.Session, tmp_path: Path, mode: str, row: int
) -> None:
    t = app.create_table({"x": X, "y": X}, name="C")
    t.set_formula("y", 'col("x")*10')
    t.set_cell(row, "y", 99)
    before, after, notes = _replay(app, app.plot_xy(t, "x", ["y"]), tmp_path, mode)
    assert before["tables"]["C"]["y"][row] == 99
    assert after["tables"] == before["tables"]
    assert len(notes) == 1 and "formula" in notes[0] and "C" in notes[0]


@pytest.mark.parametrize("mode", MODES)
def test_formula_of_a_whole_column_is_kept(app: tg.Session, tmp_path: Path, mode: str) -> None:
    t = app.create_table({"x": X, "y": X, "z": X, "s": [0.0] * 10}, name="C")
    t.set_formula("z", 'col("y")+1')  # reads a formula column further right in the script
    t.set_formula("y", 'col("x")/7')
    t.set_formula("s", 'if(i==1, 1, cell("s",i-1)*2)')
    before, after, notes = _replay(app, app.plot_xy(t, "x", ["y", "z", "s"]), tmp_path, mode)
    assert [c[4] for c in after["columns"]["C"]] == [
        "",
        'col("x")/7',
        'col("y")+1',
        'if(i==1, 1, cell("s",i-1)*2)',
    ]
    assert after == before
    assert notes == []


@pytest.mark.parametrize("mode", MODES)
def test_formula_that_reads_another_worksheet(app: tg.Session, tmp_path: Path, mode: str) -> None:
    c = app.create_table({"x": X, "y": X, "w": X}, name="C")
    app.create_table({"x": X, "y": [v * v for v in X]}, name="Src")
    c.set_formula("y", 'col("Src/y")*2')
    c.set_formula("w", 'tablecol("Src", "y")')
    before, after, notes = _replay(app, app.plot_xy(c, "x", ["y"]), tmp_path, mode)
    assert after["tables"]["C"] == before["tables"]["C"]
    assert [col[4] for col in after["columns"]["C"]] == ["", "", ""]
    assert len(notes) == 2


@pytest.mark.parametrize("mode", MODES)
def test_formula_that_reads_a_later_worksheet_of_the_graph(
    app: tg.Session, tmp_path: Path, mode: str
) -> None:
    c = app.create_table({"x": X, "y": X}, name="C")
    s = app.create_table({"x": X, "y": [v * v for v in X]}, name="Src")
    c.set_formula("y", 'col("Src/y")*2')
    g = app.plot_xy(c, "x", ["y"])
    g.add_curve(s, "y", x_col="x")
    before, after, notes = _replay(app, g, tmp_path, mode)
    assert after == before
    assert after["columns"]["C"][1][4] == 'col("Src/y")*2'
    assert notes == []


def test_values_of_a_manual_worksheet_are_kept(app: tg.Session, tmp_path: Path) -> None:
    t = app.create_table({"x": X, "y": X}, name="C")
    t.set_formula("y", 'col("x")*10')
    app.set_recalc_mode("manual")
    t.set_cell(2, "x", 3.5)  # y is out of date now, and drawn so
    before, after, notes = _replay(app, app.plot_xy(t, "x", ["y"]), tmp_path)
    assert before["tables"]["C"]["y"][2] == 30
    assert after["tables"] == before["tables"]
    assert len(notes) == 1


def test_matrix_changed_after_its_formula(app: tg.Session, tmp_path: Path) -> None:
    m = app.create_matrix(name="M", data=[[0.0] * 3 for _ in range(3)])
    m.set_formula("i*10+j/3")
    before, after, notes = _replay(app, m.plot_heatmap(), tmp_path)
    assert after["matrices"] == before["matrices"] and notes == []
    assert app.matrix("M").info()["formula"] == "i*10+j/3"
    app.matrix("M").transpose()
    before, after, notes = _replay(app, app.matrix("M").plot_heatmap(), tmp_path)
    assert before["matrices"]["M"][0][1] > 20
    assert after["matrices"] == before["matrices"]
    assert len(notes) == 1


def test_matrix_formula_that_reads_its_own_cells(app: tg.Session, tmp_path: Path) -> None:
    m = app.create_matrix(name="M", data=[[1.0, 2.0], [3.0, 4.0]])
    m.set_formula("cell(i,j)*2")
    before, after, notes = _replay(app, m.plot_heatmap(), tmp_path)
    assert after["matrices"] == before["matrices"] == {"M": [[2, 4], [6, 8]]}
    assert len(notes) == 1


# --- names and cells in the CSV file (R8-links-9) -------------------------------------------------


@pytest.mark.parametrize("mode", MODES)
@pytest.mark.parametrize(
    "names",
    [
        ("Strain (%)", "Stress (MPa)"),
        ("Strain / %", "Stress / MPa"),
        ("温度 / ℃", "応力 (MPa)"),
        ("Strain (%)", "Strain"),
        ("0", "100"),
        ("x", "2024"),
        ("#", "N"),
        ("B", "A"),
        ("# (1)", "# (2)"),
        ('x, mm', 'y "q"'),
        ("; a", "! b"),
        ("1", "A"),
    ],
)
def test_column_names_are_kept(
    app: tg.Session, tmp_path: Path, mode: str, names: Tuple[str, str]
) -> None:
    t = app.create_table({names[0]: X, names[1]: [v * v for v in X]}, name="C")
    assert [c["name"] for c in t.info()["columns"]] == list(names)
    before, after, notes = _replay(app, app.plot_xy(t, names[0], [names[1]]), tmp_path, mode)
    assert after == before
    assert notes == []


@pytest.mark.parametrize("mode", MODES)
def test_units_and_long_names_are_kept(app: tg.Session, tmp_path: Path, mode: str) -> None:
    t = app.create_table({"Strain (%)": X, "y": [v * v for v in X]}, name="C")
    t.set_meta("Strain (%)", units="mm", long_name="Displacement")
    t.set_meta("y", units="MPa")
    before, after, _ = _replay(app, app.plot_xy(t, "Strain (%)", ["y"]), tmp_path, mode)
    assert after == before


@pytest.mark.parametrize("mode", MODES)
def test_unusual_cells_are_kept(app: tg.Session, tmp_path: Path, mode: str) -> None:
    n = 6
    app.create_table(
        {
            "id": ["#A1", "#2", "# three", "001", "", " b "],
            "x": [1.0, None, 3.0, 4.0, 5.0, 6.0],
            "y": [2.0, 4.0, 6.0, 8.0, 10.0, 12.0],
            "unit": ["mm", "MPa", "%", "-", "N/A", 'q"u'],
            "empty": [None] * n,
        },
        name="DOSCAR",
    )
    t = app.table("DOSCAR")
    t.set_meta("empty", mode="numeric")
    before, after, _ = _replay(app, app.plot_xy(t, "x", ["y"]), tmp_path, mode)
    assert before["tables"]["DOSCAR"]["id"][:3] == ["#A1", "#2", "# three"]
    assert after == before


@pytest.mark.parametrize("mode", MODES)
def test_units_like_first_row_is_data(app: tg.Session, tmp_path: Path, mode: str) -> None:
    t = app.create_table({"a": ["mm", "u", "v"], "b": ["(MPa)", "w", "z"], "y": [1.0, 2, 3]}, name="C")
    before, after, _ = _replay(app, app.plot_xy(t, "a", ["y"], style="vertical_bars"), tmp_path, mode)
    assert after == before


@pytest.mark.parametrize("mode", MODES)
def test_date_columns_are_kept(app: tg.Session, tmp_path: Path, mode: str) -> None:
    app.call("table.create", name="T", columns=["y"], rows=5)
    app.table("T").set_column("y", X[:5])
    app.call(
        "table.add_column",
        table="T",
        name="when",
        plot_designation="X",
        mode="datetime",
        data=["2026-01-01 10:00:%02d.%03d" % (i, i * 7) for i in range(1, 6)],
    )
    before, after, _ = _replay(app, app.plot_xy("T", "when", ["y"]), tmp_path, mode)
    assert after == before


# --- title of a fit or function curve (R8-links-10) -----------------------------------------------


@pytest.mark.parametrize("title", ["", "My title"])
def test_added_function_is_no_graph_title(app: tg.Session, tmp_path: Path, title: str) -> None:
    t = app.create_table({"x": X, "y": [v**1.5 for v in X]}, name="C")
    g = app.plot_xy(t, "x", ["y"], style="scatter")
    app.fit_polynomial(graph=g, curve=0, order=2)
    g.call("plot.function", formula="2*x", x_min=1, x_max=10)
    g.set_title(title)
    before, after, _ = _replay(app, g, tmp_path)
    assert before["layers"][0][0] == title
    assert after["layers"] == before["layers"]
    assert after["curves"] == before["curves"]


# --- row range of a curve (R8-links-11) -----------------------------------------------------------


def test_row_range_of_a_curve_is_noted(app: tg.Session, tmp_path: Path) -> None:
    t = app.create_table({"x": X, "y": X}, name="C")
    app.plot_xy(t, "x", ["y"], graph_name="G")
    prj = tmp_path / "range.sciprj"
    app.save_project(prj)
    text = prj.read_text(encoding="utf-8")
    line = re.search(r"(?m)^curve\t.*$", text)
    assert line
    fields = line[0].split("\t")
    fields[-3:-1] = ["2", "6"]  # first and last row
    prj.write_text(text.replace(line[0], "\t".join(fields)), encoding="utf-8", newline="\n")
    app.open_project(prj, force=True)
    before, after, notes = _replay(app, app.graph("G"), tmp_path)
    assert len(notes) == 1 and "row" in notes[0]


# --- precision (R8-links-12) ----------------------------------------------------------------------


def test_numbers_keep_all_their_digits(app: tg.Session, tmp_path: Path) -> None:
    ms = [1735689600 + i * 0.001 for i in range(1, 11)]
    t = app.create_table(
        {"t": ms, "y": [math.pi * 1e-19 * v for v in X], "u": [0.1 * v for v in X]}, name="C"
    )
    g = app.plot_xy(t, "t", ["y", "u"])
    g.set_axis("x", min=1735689600.0005, max=1735689600.0105)
    before, after, _ = _replay(app, g, tmp_path)
    assert before["tables"]["C"]["t"] == ms
    assert before["layers"][0][1]["x"][5][0] == "1735689600.002"
    assert after["tables"] == before["tables"]
    assert after["layers"] == before["layers"]


def test_matrix_keeps_all_digits(app: tg.Session, tmp_path: Path) -> None:
    m = app.create_matrix(name="M", data=[[1 / 3 + i * 1e-14, 1e9 + j / 7] for i in range(3) for j in (1,)])
    m.set_coordinates(1735689600.001, 1735689600.002, 1 / 3, 2 / 3)
    before, after, _ = _replay(app, m.plot_heatmap(), tmp_path)
    assert after["matrices"] == before["matrices"]
    assert after["layers"] == before["layers"]
    info = app.matrix("M").info()
    assert (info["x_min"], info["x_max"], info["y_min"]) == (1735689600.001, 1735689600.002, 1 / 3)


@pytest.mark.parametrize("style", ["colormap", "contour"])
@pytest.mark.parametrize("value", [0.0, 5.0])
def test_matrix_of_equal_cells(app: tg.Session, tmp_path: Path, value: float, style: str) -> None:
    m = app.create_matrix(name="M", data=[[value] * 4 for _ in range(3)])
    before, after, _ = _replay(app, app.plot_matrix(m, style=style), tmp_path)
    assert after == before


def test_short_numbers_stay_short(app: tg.Session) -> None:
    t = app.create_table({"x": [0.1, 0.2, 100000000.0], "y": [1e-19, 1602.0, 10.0]}, name="C")
    code = app.plot_xy(t, "x", ["y"]).to_python_script()
    assert "'x': [0.1, 0.2, 100000000]" in code
    assert "'y': [1e-19, 1602, 10]" in code


# --- round trip of different kinds of graphs (lead) -----------------------------------------------


def _base(app: tg.Session) -> tg.TableProxy:
    t = app.create_table(
        {
            "時間 (s)": [v / 3 for v in X],
            "応力 / MPa": [v**1.5 for v in X],
            "y2": [70 - 5 * v / 7 for v in X],
            "f": X,
            "e": [0.5 + v / 30 for v in X],
        },
        name="試料1",
    )
    t.set_formula("f", 'col("時間 (s)")*2+0.1')
    return t


def _errors(app: tg.Session) -> tg.GraphProxy:
    return app.plot_xy(
        _base(app), "時間 (s)", ["応力 / MPa", "f"], style="scatter", y_err_cols=["e", "e"]
    )


def _double_y(app: tg.Session) -> tg.GraphProxy:
    return app.plot_double_y(_base(app), "時間 (s)", "応力 / MPa", "y2")


def _merged(app: tg.Session) -> tg.GraphProxy:
    t = _base(app)
    a = app.plot_xy(t, "時間 (s)", ["応力 / MPa"], graph_name="P1")
    b = app.plot_xy(t, "時間 (s)", ["f"], graph_name="P2")
    b.set_axis("y", scale="log")
    return app.merge_graphs([a, b], cols=2)


def _log_reversed(app: tg.Session) -> tg.GraphProxy:
    g = app.plot_xy(_base(app), "時間 (s)", ["応力 / MPa"])
    g.set_axis("y", scale="log", min=1 / 3, max=300 / 7)
    g.set_axis("x", min=11 / 3, max=0.1)
    g.set_title("応力 $sigma")
    return g


def _bars(app: tg.Session) -> tg.GraphProxy:
    return app.plot_xy(_base(app), "時間 (s)", ["f", "y2"], style="vertical_bars")


def _box(app: tg.Session) -> tg.GraphProxy:
    return app.plot_box(_base(app).name, ["応力 / MPa", "f"])


def _histogram(app: tg.Session) -> tg.GraphProxy:
    return app.plot_histogram(_base(app).name, ["応力 / MPa"], bins=4)


def _heatmap(app: tg.Session) -> tg.GraphProxy:
    m = app.create_matrix(name="行列1", data=[[i * j / 7 for j in range(6)] for i in range(5)])
    m.set_coordinates(-1 / 3, 1 / 3, 10, 20)
    return m.plot_heatmap()


def _color_scatter(app: tg.Session) -> tg.GraphProxy:
    return app.plot_color_scatter(_base(app).name, "時間 (s)", "応力 / MPa", "f")


def _function(app: tg.Session) -> tg.GraphProxy:
    return app.plot_function("exp(-x^2)*sin(3*x)", -math.pi, math.pi)


def _fit(app: tg.Session) -> tg.GraphProxy:
    g = app.plot_xy(_base(app), "時間 (s)", ["応力 / MPa"], style="scatter")
    app.fit_polynomial(graph=g, curve=0, order=3)
    return g


def _inset(app: tg.Session) -> tg.GraphProxy:
    g = app.plot_xy(_base(app), "時間 (s)", ["応力 / MPa"])
    g.add_inset(x_min=1 / 3, x_max=4 / 3, y_min=0.5, y_max=20 / 3)
    return g


def _pie(app: tg.Session) -> tg.GraphProxy:
    return app.plot_pie(_base(app).name, "応力 / MPa")


@pytest.mark.parametrize("mode", MODES)
@pytest.mark.parametrize(
    "make",
    [
        _errors,
        _double_y,
        _merged,
        _log_reversed,
        _bars,
        _box,
        _histogram,
        _heatmap,
        _color_scatter,
        _function,
        _fit,
        _inset,
        _pie,
    ],
)
def test_round_trip(
    app: tg.Session, tmp_path: Path, mode: str, make: Callable[[tg.Session], tg.GraphProxy]
) -> None:
    before, after, _ = _replay(app, make(app), tmp_path, mode)
    if make is _inset:  # the labels of the small frame are fewer than on a frame of its own
        for state in (before, after):
            state["layers"][1] = {k: v[:5] for k, v in state["layers"][1][1].items()}
    for part in before:
        assert after[part] == before[part], part

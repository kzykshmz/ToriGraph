"""Regression tests for copies of a graph for other tables (graph.batch_clone) and for batch_peaks."""

from __future__ import annotations

import json
import warnings
from typing import Any, Dict, List, Tuple

import pytest

import torigraph as tg

np = pytest.importorskip("numpy")

XY = {"x": "X", "a": "Y", "b": "Y", "c": "Y"}


def _table(app: tg.Session, name: str, factor: float, rows: int = 12) -> tg.TableProxy:
    rng = np.random.default_rng(int(factor))
    data = {"x": np.arange(rows) + 1.0, **{k: rng.uniform(1, 5, rows) * factor for k in "abc"}}
    return app.create_table(data, name=name, designations=XY)


def _tables(app: tg.Session) -> Tuple[tg.TableProxy, tg.TableProxy]:
    app.call("app.new_project", force=True)
    return _table(app, "A", 1), _table(app, "B", 7, 15)


def _clone(graph: tg.GraphProxy, table: Any, **kwargs: Any) -> Tuple[List[str], str]:
    """Names of the new graphs and the text of all warnings."""
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        res = graph.batch_clone([table], **kwargs)
    return res["cloned_graphs"], "\n".join(str(w.message) for w in caught)


def _layers(app: tg.Session, graph: str) -> List[Dict[str, Any]]:
    return app.call("graph.get_info", graph=graph)["layers"]


def _curves(app: tg.Session, graph: str) -> List[Dict[str, Any]]:
    return [c for layer in _layers(app, graph) for c in layer["curves"]]


def _titles(app: tg.Session, graph: str) -> List[str]:
    axes = _layers(app, graph)[0]["axes"]
    return [axes[k]["title"] for k in ("x", "y")]


def _graph(app: tg.Session, made: Any) -> tg.GraphProxy:
    return made if isinstance(made, tg.GraphProxy) else tg.GraphProxy(app, made["graph"])


CALCULATED = {
    "stacked": lambda app, t: app.plot_stacked_bars(t, "x", ["a", "b"]),
    "stacked_100": lambda app, t: app.plot_stacked_bars(t, "x", ["a", "b"], percent_100=True),
    "qq": lambda app, t: app.plot_qq(t, "a"),
    "pareto": lambda app, t: app.plot_pareto(t, "a", category_col="x"),
    "ternary": lambda app, t: app.plot_ternary(t, "a", "b", "c"),
    "lognormal": lambda app, t: app.probability_plot(t, "a"),
    "paired": lambda app, t: app.paired_plot(t, "a", "b"),
    "bland_altman": lambda app, t: app.bland_altman(t, "a", "b"),
    "arrhenius": lambda app, t: app.arrhenius(t, "a", "b"),
    "weibull": lambda app, t: app.weibull(t, "a"),
    "polar": lambda app, t: app.plot_polar(t, "x", "a"),
    "density": lambda app, t: app.plot_density2d(t, "a", "b"),
}


@pytest.mark.parametrize("kind", list(CALCULATED))
def test_batch_clone_refuses_a_graph_of_calculated_values(tg_app: tg.Session, kind: str) -> None:
    """Raw columns of B stood on the axes of the analysis, or the graph showed the data of A."""
    a, b = _tables(tg_app)
    g = _graph(tg_app, CALCULATED[kind](tg_app, a))
    before = len(tg_app.list_windows())
    names, message = _clone(g, b)
    assert names == [] and "'B'" in message and "calculated" in message
    assert len(tg_app.list_windows()) == before
    with pytest.raises(tg.ToriGraphError, match="calculated"):
        tg_app.call("graph.batch_clone", graph=g.name, table="B")


def test_batch_clone_draws_calculated_sheets_of_the_same_kind(tg_app: tg.Session) -> None:
    a, b = _tables(tg_app)
    g = tg_app.plot_qq(a, "a")
    other = _curves(tg_app, tg_app.plot_qq(b, "b").name)
    (name,), message = _clone(g, "BQQ")
    got = _curves(tg_app, name)
    assert message == "" and [c["title"] for c in got] == [c["title"] for c in other]
    assert [c["y_max"] for c in got] == [c["y_max"] for c in other]

    g = tg_app.plot_stacked_bars(a, "x", ["a", "b"])
    sheet = _curves(tg_app, tg_app.plot_stacked_bars(b, "x", ["a", "b"]).name)[0]["title"].rsplit("_", 1)[0]
    (name,), message = _clone(g, sheet)
    assert message == "" and all(c["title"].startswith(sheet) for c in _curves(tg_app, name))


def test_batch_clone_draws_results_the_user_has_plotted(tg_app: tg.Session) -> None:
    """A table with a common column name is data, also when another table has no such column."""
    a, b = _tables(tg_app)
    t = tg_app.create_table({"x": [1.0, 2.0], "Residual": [1.0, 2.0]}, name="R")
    (name,), message = _clone(tg_app.plot_xy(t, "x", ["Residual"]), b)
    assert [c["title"] for c in _curves(tg_app, name)] == ["B_a"] and message == ""


def test_batch_clone_of_measured_columns_beside_calculated_ones(tg_app: tg.Session) -> None:
    """A calculated column in the user's own table does not make its other columns results."""
    _, b = _tables(tg_app)
    own = {"x": [1.0, 2.0], "a": [1.0, 2.0], "InvT": [3.0, 4.0], "Predicted_Y": [1.0, 2.0]}
    t = tg_app.create_table(own, name="Own")
    for y, drawn in (("a", "B_a"), ("InvT", "B_b")):
        (name,), message = _clone(tg_app.plot_xy(t, "x", [y]), b)
        assert [c["title"] for c in _curves(tg_app, name)] == [drawn] and message == ""


def test_batch_clone_of_a_matrix(tg_app: tg.Session) -> None:
    a, b = _tables(tg_app)
    m = tg_app.create_matrix([[1.0, 2.0], [3.0, 4.0]], name="M")
    g = tg_app.plot_heatmap(m)
    names, message = _clone(g, b)
    assert names == [] and "M" in message

    # Together with curves the picture stays, but it is said that it is not from the new table.
    g.add_curve(a, "a", "x")
    assert [c["title"] for c in _curves(tg_app, g.name)] == ["A_a"]
    (name,), message = _clone(g, b)
    assert [c["title"] for c in _curves(tg_app, name)] == ["B_a"]
    assert _layers(tg_app, name)[0]["spectrograms"] and "still shows M" in message
    (name,), message = _clone(g, a)
    assert message == ""


@pytest.mark.parametrize("plot", ["plot_box", "plot_violin"])
def test_batch_clone_of_a_box_uses_all_rows(tg_app: tg.Session, plot: str) -> None:
    """The box of a longer table showed only as many rows as the first table had."""
    tg_app.call("app.new_project", force=True)
    t1 = tg_app.create_table({"h": np.arange(20.0), "k": np.arange(20.0)}, name="H1")
    t2 = tg_app.create_table({"h": np.arange(50.0), "k": np.arange(50.0)}, name="H2")
    t3 = tg_app.create_table({"h": np.arange(8.0), "k": np.arange(8.0)}, name="H3")
    g = getattr(tg_app, plot)(t1, ["h", "k"])
    for table, rows in ((t2, 50), (t3, 8)):
        (name,), _ = _clone(g, table)
        assert [(c["points"], c["y_max"]) for c in _curves(tg_app, name)] == [(rows, rows - 1.0)] * 2


def _bins(app: tg.Session, graph: str) -> List[Tuple[int, float, float]]:
    return [(c["points"], round(c["x_min"], 6), round(c["x_max"], 6)) for c in _curves(app, graph)]


def test_batch_clone_fits_the_bins_to_the_new_data(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    x = np.arange(200.0)
    h = tg_app.create_table({"h": x, "k": x + 50}, name="H", designations={"h": "Y", "k": "Y"})
    h2 = tg_app.create_table({"h": 2 * x + 100, "k": 2 * x}, name="H2", designations={"h": "Y", "k": "Y"})

    # bins=N: N bins over the range of the data, of all curves together
    for cols in (["h"], ["h", "k"]):
        for kwargs in ({"bins": 10}, {"bin_size": 30.0}):
            fresh = _bins(tg_app, tg_app.plot_histogram(h2, cols, **kwargs).name)
            (name,), _ = _clone(tg_app.plot_histogram(h, cols, **kwargs), h2)
            assert _bins(tg_app, name) == fresh, (cols, kwargs)

    # A range that was asked for keeps its grid; it is extended only for values outside.
    g = tg_app.plot_histogram(h, ["h"], bin_size=50.0, bin_min=0.0, bin_max=200.0)
    inside = tg_app.create_table({"h": x / 2 + 3}, name="In", designations={"h": "Y"})
    (name,), _ = _clone(g, inside)
    assert _bins(tg_app, name) == [(4, 25.0, 175.0)]
    (name,), _ = _clone(g, h2)  # 100 .. 498
    assert _bins(tg_app, name) == [(8, 125.0, 475.0)]

    # A range that cut off values of the first data does so for the new data.
    g = tg_app.plot_histogram(h, ["h"], bin_size=10.0, bin_min=50.0, bin_max=150.0)
    (name,), _ = _clone(g, h2)
    assert _bins(tg_app, name) == [(10, 55.0, 145.0)]


@pytest.mark.parametrize("plot", ["plot_xy", "plot_bars", "plot_waterfall", "plot_histogram", "plot_box"])
def test_batch_clone_has_the_unit_of_the_new_columns(tg_app: tg.Session, plot: str) -> None:
    """With two curves the title 'Y / N' stayed on data in kelvin."""
    tg_app.call("app.new_project", force=True)
    x = np.arange(1, 21.0)

    def table(name: str, cols: Tuple[str, str], units: Dict[str, str]) -> tg.TableProxy:
        data = {"x": x, cols[0]: x * 2, cols[1]: x**2}
        return tg_app.create_table(
            data, name=name, designations={"x": "X", cols[0]: "Y", cols[1]: "Y"}, units=units)

    a = table("A", ("F1", "F2"), {"x": "mm", "F1": "N", "F2": "N"})
    b = table("B", ("T1", "T2"), {"x": "s", "T1": "K", "T2": "K"})
    c = table("C", ("U1", "U2"), {})

    def draw(t: tg.TableProxy, cols: List[str]) -> tg.GraphProxy:
        args = (t, cols) if plot in ("plot_histogram", "plot_box") else (t, "x", cols)
        return getattr(tg_app, plot)(*args)

    g = draw(a, ["F1", "F2"])
    assert any(s.endswith("/ N") for s in _titles(tg_app, g.name))
    for t, cols in ((b, ["T1", "T2"]), (c, ["U1", "U2"])):
        (name,), _ = _clone(g, t)
        assert _titles(tg_app, name) == _titles(tg_app, draw(t, cols).name)

    axis = "x" if plot == "plot_histogram" else "y"
    g.set_axis(axis, title="Load / N")  # by hand
    (name,), _ = _clone(g, b)
    assert "Load / N" in _titles(tg_app, name)


def test_batch_clone_has_no_long_name_of_the_old_columns(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    x = np.arange(1, 21.0)
    a = tg_app.create_table({"x": x, "F1": x, "F2": x**2}, name="A", units={"F1": "N", "F2": "N"},
                            long_names={"F1": "Force", "F2": "Force"})
    b = tg_app.create_table({"x": x, "T1": x, "T2": x**2}, name="B", units={"T1": "K", "T2": "K"})
    g = tg_app.plot_xy(a, "x", ["F1", "F2"])
    assert _titles(tg_app, g.name)[1] == "Force / N"
    (name,), _ = _clone(g, b)
    assert _titles(tg_app, name)[1] == "Y / K"


def test_batch_clone_of_a_pie_names_the_new_slices(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    p1 = tg_app.create_table({"n": ["a", "b", "c"], "v": [1.0, 2.0, 3.0]}, name="P1")
    p2 = tg_app.create_table({"n": ["p", "q", "r", "s", "t"], "v": [10.0, 20.0, 30.0, 5.0, 7.0]}, name="P2")
    p3 = tg_app.create_table({"n": ["u", "w"], "v": [1.0, 3.0]}, name="P3")

    def legend(graph: str) -> str:
        return _layers(tg_app, graph)[0]["legend_text"].strip()

    g = tg_app.plot_pie(p1, "v")
    for t in (p2, p3):
        (name,), _ = _clone(g, t)
        assert legend(name) == legend(tg_app.plot_pie(t, "v").name)
    assert "p (13.9%)" in legend(_clone(g, p2)[0][0])
    # The copy goes on following its table, and names written by hand stay.
    p3.set_column("v", [1.0, 1.0])
    assert legend(name) == "\\p{1}u (50.0%)\n\\p{2}w (50.0%)"
    g.set_legend(text="\\p{1}First (16.7%)\n\\p{2}b (33.3%)\n\\p{3}c (50.0%)")
    (name,), _ = _clone(g, p3)
    assert legend(name) == "\\p{1}First (50.0%)\n\\p{2}w (50.0%)"


def test_batch_clone_with_a_column_named_like_its_table(tg_app: tg.Session) -> None:
    """The curve of 'y' became one of 'T_y' in a table T."""
    tg_app.call("app.new_project", force=True)
    x = np.arange(1, 6.0)
    t = tg_app.create_table({"x": x, "y": 2 * x, "T_y": 100 * x}, name="T",
                            designations={"x": "X", "y": "Y", "T_y": "Y"})
    for col, top in (("y", 10.0), ("T_y", 500.0)):
        g = tg_app.plot_xy(t, "x", [col])
        assert _curves(tg_app, g.name)[0]["y_max"] == top
        (name,), _ = _clone(g, t)
        assert _curves(tg_app, name)[0]["y_max"] == top


def test_batch_peaks_reports_no_peak_where_there_is_none(tg_app: tg.Session) -> None:
    """A constant column had a peak with 100 % of the area and R2 = 1."""
    tg_app.call("app.new_project", force=True)
    x = np.linspace(0, 100, 301)
    peak = 10 * np.exp(-4 * np.log(2) * ((x - 30) / 6) ** 2)
    data = {"x": x, "p": peak + 1, "tiny": peak * 1e-9, "flat": np.full(301, 3.0), "neg": -peak}
    t = tg_app.create_table(data, name="T")
    rows = tg_app.batch_peaks(t, "x", ["p", "tiny", "flat", "neg"])["summary"]["data"]
    found = {r["Curve"]: r for r in rows}
    assert len(rows) == 4
    for curve, height in (("T_p", 10.0), ("T_tiny", 1e-8)):
        assert found[curve]["Center"] == pytest.approx(30.0, abs=1e-3)
        assert found[curve]["Height"] == pytest.approx(height, rel=1e-3)
        assert found[curve]["Peak"] == 1
    text = tg_app.create_table({"x": x, "t": ["q"] * 301, "p": peak}, name="U")
    rows = tg_app.batch_peaks(text, "x", ["t", "p"])["summary"]["data"]
    assert [r["Curve"] for r in rows] == ["U_t", "U_p"] and rows[1]["Center"] == pytest.approx(30.0)
    found["U_t"] = rows[0]
    for curve in ("T_flat", "T_neg", "U_t"):
        values = {k: v for k, v in found[curve].items() if k not in ("Curve", "Profile")}
        assert all(v is None for v in values.values()), json.dumps(found[curve])

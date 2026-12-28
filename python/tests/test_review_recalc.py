"""Regression tests of the review: values written over JSON-RPC into formula columns, quantile
fits, and graphs copied to other tables."""
from __future__ import annotations

import math
import random
import warnings

import pytest

pytestmark = pytest.mark.app

WRITES = {
    "set_cell": ("table.set_cell", {"row": 1, "col": "B", "value": 99}, [None, 99, None]),
    "set_cell_empty": ("table.set_cell", {"row": 1, "col": "B", "value": None}, [None, "empty", None]),
    "set_cell_text": ("table.set_cell", {"row": 1, "col": "B", "value": "99"}, [None, 99, None]),
    "set_column": ("table.set_column_data", {"col": "B", "data": [7, 8, 9]}, [7, 8, 9]),
    "set_column_short": ("table.set_column_data", {"col": "B", "data": [7]}, [7, "empty", "empty"]),
    "set_data_dict": ("table.set_data_dict", {"data": {"B": [7, 8, 9]}}, [7, 8, 9]),
    "paste_tsv": (
        "table.paste_tsv",
        {"text": "7\n8", "start_row": 1, "start_col": 1, "header": False},
        [None, 7, 8],
    ),
}


@pytest.mark.parametrize("name", list(WRITES))
def test_value_replaces_the_formula_of_its_cells(tg_app, name):
    method, params, expected = WRITES[name]
    t = tg_app.create_table(data={"A": [1, 2, 3], "B": [0, 0, 0]})
    tg_app.call("table.set_formula", table=t.name, col="B", formula='col("A")*10')
    assert t.get_column("B") == [10, 20, 30]

    tg_app.call(method, table=t.name, **params)
    for row, value in enumerate([4, 5, 6]):  # B = A*10 again where the formula is left
        tg_app.call("table.set_cell", table=t.name, row=row, col="A", value=value)
    wanted = [
        10 * a if e is None else None if e == "empty" else e
        for a, e in zip([4, 5, 6], expected)
    ]
    assert t.get_column("B") == wanted
    tg_app.call("table.recalculate", table=t.name)
    assert t.get_column("B") == wanted


def test_paste_beside_a_formula_column_updates_it(tg_app):
    t = tg_app.create_table(data={"A": [1, 2, 3], "B": [0, 0, 0]})
    tg_app.call("table.set_formula", table=t.name, col="B", formula='col("A")*10')
    tg_app.call("table.set_column_data", table=t.name, col="A", data=[4, 5, 6])
    assert t.get_column("B") == [40, 50, 60]


def _clone_text(app, graph, table):
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        res = graph.batch_clone([table])
    return res["cloned_graphs"], "\n".join(str(w.message) for w in caught)


def test_batch_clone_leaves_out_a_curve_without_its_x_column(tg_app):
    """The first X column of the target stood in: stress over time below the title 'Strain'."""
    tg_app.new_project(force=True)
    v = [float(i) for i in range(1, 11)]
    a = tg_app.create_table({"time": v, "strain": v, "stress": v}, name="A")
    b = tg_app.create_table({"time": [10 * i for i in v], "stress": v}, name="B")
    c = tg_app.create_table({"n": v, "time": [10 * i for i in v], "stress": v}, name="C")
    c.set_meta("n", plot_designation="Y")
    c.set_meta("time", plot_designation="X")
    g = tg_app.plot_xy(a, "strain", ["stress"], graph_name="G")
    names, message = _clone_text(tg_app, g, b)
    assert names == [] and "B" in message

    g.add_curve(a, "stress", x_col="time")
    names, message = _clone_text(tg_app, g, b)
    curves = tg_app.call("graph.get_info", graph=names[0])["layers"][0]["curves"]
    assert len(curves) == 1 and curves[0]["x_max"] == 100 and "A_stress" in message

    # The X column of a table with another place and name for it is still the X column.
    d = tg_app.create_table({"t": v, "stress": v}, name="D")
    g = tg_app.plot_xy(d, "t", ["stress"], graph_name="G2")
    names, message = _clone_text(tg_app, g, c)
    curves = tg_app.call("graph.get_info", graph=names[0])["layers"][0]["curves"]
    assert len(curves) == 1 and curves[0]["x_max"] == 100 and message == ""


def test_batch_clone_without_the_colour_column_has_no_colour_axis(tg_app):
    """The axis of the colour bar stayed, with the title 'z' and the numbers of Y."""
    tg_app.new_project(force=True)
    v = [float(i) for i in range(1, 21)]
    tg_app.create_table({"x": v, "y": v, "z": v}, name="A")
    c = tg_app.create_table({"x": v, "y": v}, name="C")
    g = tg_app.plot_color_scatter(table="A", x="x", y="y", z="z")
    (name,), message = _clone_text(tg_app, g, c)
    assert "A_z" in message

    def right(graph):
        axis = tg_app.call("graph.get_info", graph=graph)["layers"][0]["axes"]["right"]
        return {k: axis[k] for k in ("title", "enabled", "min", "max", "ticks_style")}

    plain = tg_app.plot_xy(c, "x", ["y"], style="scatter", graph_name="Plain")
    assert right(g.name)["title"] == "z"
    assert right(name) == right(plain.name)


def test_fit_quantile_converges_on_ordinary_data(tg_app):
    """One call in ten said 'needs a curve with at least 2 valid points' beside a right line."""
    def loss(tau, x, y, a, b):
        return sum(max(tau * (q - a - b * p), (tau - 1) * (q - a - b * p)) for p, q in zip(x, y))

    for seed in range(12):
        rng = random.Random(seed)
        n = 24 + seed
        x = [10.0 * i / (n - 1) for i in range(n)]
        y = [1 + 2 * v + rng.gauss(0, 1) for v in x]
        t = tg_app.create_table({"x": x, "y": y})
        for tau in (0.1, 0.25, 0.5, 0.75):
            r = tg_app.fit_quantile(tau, table=t, x_col="x", y_col="y")
            assert r["ok"] is True and r["converged"] is True and "error" not in r, (seed, tau, r)
            best = min(
                loss(tau, x, y, y[i] - s * x[i], s)
                for i in range(n)
                for j in range(i)
                for s in [(y[i] - y[j]) / (x[i] - x[j])]
            )
            assert loss(tau, x, y, r["intercept"], r["slope"]) <= best * (1 + 1e-5), (seed, tau)
            assert math.isfinite(r["slope_se"])
        tg_app.close_window(t.name)


def test_robust_fit_that_does_not_settle_says_so(tg_app):
    """It said 'needs a curve with at least 2 valid points' for a curve with 15 points."""
    rng = random.Random(30)
    n = rng.choice([3, 4, 5, 8, 15, 30, 45])
    x = [45000 + i / 24 for i in range(n)]
    t = tg_app.create_table({"x": x, "y": [rng.gauss(0, 1) for _ in x]})
    r = tg_app.fit_robust(table=t, x_col="x", y_col="y", method="bisquare")
    assert r["ok"] is False and math.isfinite(r["slope"])
    assert "did not settle" in r["convergence_message"] and "error" not in r

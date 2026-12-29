"""Regression tests for bar, box, pie and 3D bar charts (review round 11)."""

from __future__ import annotations

import warnings
from pathlib import Path
from typing import Any, Callable, Dict, List, Tuple

import pytest

import torigraph as tg

NAN = float("nan")


def _made(make: Callable[[], Any]) -> Tuple[Any, str]:
    """What the call returns and the text of all its warnings."""
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        res = make()
    return res, "\n".join(str(w.message) for w in caught)


def _layer(g: tg.GraphProxy) -> Dict[str, Any]:
    return g.inspect()["layers"][0]


def _parts(app: tg.Session) -> tg.TableProxy:
    return app.create_table(
        {"m": ["Al", "Cu", "Zn"], "a": [1.0, 2, 3], "b": [2.0, 3, 1], "ea": [0.5] * 3, "eb": [0.3, NAN, 2]}
    )


# --------------------------------------------------------------------------- stacked bars


@pytest.mark.parametrize("horizontal", [False, True])
@pytest.mark.parametrize("via", ["plot_bars", "plot_stacked_bars", "style"])
def test_stacked_bars_have_the_error_bars_asked_for(
    tg_app: tg.Session, tmp_path: Path, via: str, horizontal: bool
) -> None:
    """R11-chartzoo-1 / R11-mistakes-6: y_err_col and y_err_cols were accepted and dropped."""
    t = _parts(tg_app)
    make: Dict[str, Callable[..., Any]] = {
        "plot_bars": lambda **k: tg_app.plot_bars(t, "m", ["a", "b"], stacked=True, **k),
        "plot_stacked_bars": lambda **k: tg_app.plot_stacked_bars(t, "m", ["a", "b"], **k),
        "style": lambda **k: tg_app.plot_xy(t, "m", ["a", "b"], style="stacked_bars", **k),
    }

    def drawn(**errors: Any) -> Tuple[int, float]:
        g, said = _made(lambda: make[via](horizontal=horizontal, **errors))
        assert said == ""
        layer = _layer(g)
        assert [c["points"] for c in layer["curves"][:2]] == [3, 3]
        assert "ea" not in layer["legend"]["text"] and "err" not in layer["legend"]["text"]
        return len(layer["curves"]) - 2, layer["axes"]["x" if horizontal else "y"]["max"]

    none, top = drawn()
    assert none == 0
    n, higher = drawn(y_err_cols=["ea", "eb"])
    assert n == 2 and higher > 4 + 2 and higher > top  # Zn: 3 + 1, eb = 2
    assert drawn(y_err_cols=[None, "eb"])[0] == 1
    assert drawn(y_err_cols="eb" if via != "style" else ["eb"])[0] == 1
    assert drawn(y_err_col="ea")[0] == 2  # one column for all series, as in plot_xy
    for wrong in ({"y_err_col": "nope"}, {"y_err_cols": ["ea", "nope"]}, {"y_err_col": "m"}):
        with pytest.raises(tg.RpcError):
            make[via](horizontal=horizontal, **wrong)


def test_error_bars_of_stacked_bars_stand_at_the_top_of_their_part(tg_app: tg.Session) -> None:
    t = tg_app.create_table({"x": [1.0, 2], "a": [1.0, -2], "b": [3.0, -2], "ea": [0.5, 0.4], "eb": [0.2, 0.8]})
    for percent, want in ((False, [[1, -2], [4, -4]]), (True, [[25, -50], [100, -100]])):
        g = tg_app.plot_stacked_bars(t, "x", ["a", "b"], y_err_cols=["ea", "eb"], percent_100=percent)
        curves = _layer(g)["curves"]
        assert len(curves) == 4
        bars = curves[0]["y_column"].rsplit("_", 1)[0]
        data = {n: tg_app.table(bars).get_column(n) for n in ("a", "b", "ea", "eb")}
        assert [data["a"], data["b"]] == [pytest.approx(v) for v in want]
        scale = 25 if percent else 1
        assert data["ea"] == pytest.approx([0.5 * scale, 0.4 * scale])
        assert data["eb"] == pytest.approx([0.2 * scale, 0.8 * scale])
        axis = _layer(g)["axes"]["y"]
        assert (axis["min"], axis["max"]) == (-100, 100) if percent else axis["min"] < -4.8


def test_stacked_bars_name_the_parameters_they_do_not_use(tg_app: tg.Session) -> None:
    """R11-mistakes-6: alpha was listed for plot.stacked_bars and had no effect."""
    t = _parts(tg_app)
    for make in (
        lambda: tg_app.plot_stacked_bars(t, "m", ["a", "b"], alpha=0.3),
        lambda: tg_app.plot_xy(t, "m", ["a", "b"], style="stacked_bars", alpha=0.3),
    ):
        assert "alpha" in _made(make)[1]


@pytest.mark.parametrize("horizontal", [False, True])
@pytest.mark.parametrize("percent", [False, True])
def test_stacked_bars_have_a_date_axis(tg_app: tg.Session, horizontal: bool, percent: bool) -> None:
    """R11-chartzoo-3: dates became categories with equal steps and labels with 00:00:00.000."""
    t = tg_app.create_table(
        {"d": ["2026-01-01", "2026-01-05", "2026-03-01", "2026-04-01"], "v": [1.0, 3, 2, 4], "w": [2.0, 1, 3, 2]}
    )
    t.set_meta("d", mode="datetime")
    axis = "y" if horizontal else "x"
    plain = _layer(tg_app.plot_bars(t, "d", ["v", "w"], horizontal=horizontal))["axes"][axis]
    layer = _layer(tg_app.plot_stacked_bars(t, "d", ["v", "w"], horizontal=horizontal, percent_100=percent))
    ax = layer["axes"][axis]
    assert ax["min"] == pytest.approx(plain["min"], abs=10) and ax["min"] > 2.4e6
    assert ax["max"] > plain["min"] + 90
    assert not [s for s in ax["tick_labels"] if "00:00" in s]
    assert {c["points"] for c in layer["curves"]} == {4}


def test_stacked_bars_leave_out_a_column_without_values(tg_app: tg.Session) -> None:
    t = tg_app.create_table({"m": ["p", "q"], "a": [1.0, 2], "no": [NAN, NAN], "b": [2.0, 1], "e": [0.1, 0.2]})
    g, said = _made(lambda: tg_app.plot_stacked_bars(t, "m", ["a", "no", "b"], y_err_cols=[None, None, "e"]))
    layer = _layer(g)
    assert "'no'" in said and "left out" in said
    assert len(layer["curves"]) == 3 and "no" not in layer["legend"]["text"]


# --------------------------------------------------------------------------- horizontal bars


@pytest.mark.parametrize("units", [None, {"Yield": "MPa", "UTS": "MPa"}])
def test_value_axis_of_horizontal_bars_is_not_named_after_the_first_series(
    tg_app: tg.Session, units: Any
) -> None:
    """R11-chartzoo-7"""
    t = tg_app.create_table({"m": ["Al", "Cu"], "Yield": [1.0, 2], "UTS": [2.0, 3]}, units=units)

    def titles(cols: List[str], horizontal: bool) -> List[str]:
        axes = _layer(tg_app.plot_bars(t, "m", cols, horizontal=horizontal))["axes"]
        return [axes[k]["title"] for k in ("x", "y")]

    # as vertical bars: no title, or the unit they share
    assert titles(["Yield", "UTS"], False)[1] == ("Y / MPa" if units else "")
    assert titles(["Yield", "UTS"], True) == ["X / MPa" if units else "", "m"]
    assert titles(["UTS"], True)[0].startswith("UTS")


# --------------------------------------------------------------------------- pareto charts


def test_pareto_chart_names_the_negative_values_it_leaves_out(tg_app: tg.Session) -> None:
    """R11 lead-10: the shares were those of the other values, without a word."""
    t = tg_app.create_table({"c": ["p", "q", "r", "s"], "v": [3.0, -5, 2, -1]})
    g, said = _made(lambda: tg_app.plot_pareto(t, "v", category_col="c"))
    assert _layer(g)["curves"][0]["points"] == 2
    assert "2 negative" in said and "'v'" in said
    t.set_column("v", [3.0, 5, 2, 0])
    assert _made(lambda: tg_app.plot_pareto(t, "v", category_col="c"))[1] == ""


# --------------------------------------------------------------------------- pies


@pytest.mark.parametrize("n", [4, 8, 9, 14, 20])
def test_legend_of_a_pie_leaves_room_for_the_pie(tg_app: tg.Session, n: int) -> None:
    """R11-chartzoo-5: the legend was printed over the pie."""
    t = tg_app.create_table({"l": [f"Element {i}" for i in range(n)], "v": [i + 1.0 for i in range(n)]})
    g = tg_app.plot_pie(t, "v", label_col="l")
    for restyle in (lambda: None, lambda: g.apply_style_preset("isij_85mm")):
        restyle()
        layer = _layer(g)
        _, top, width, height = layer["legend"]["bbox_px"]
        _, canvas_top, canvas_width, canvas_height = layer["canvas_rect_px"]
        # the pie is drawn below the legend, as long as that ends above 0.72 of the height
        assert top + height - canvas_top <= 0.71 * canvas_height
        assert width <= canvas_width + 1
        assert layer["legend"]["text"].count("Element") == n


# --------------------------------------------------------------------------- columns without values


def _with_gap(app: tg.Session) -> tg.TableProxy:
    return app.create_table({"x": [NAN] * 4, "ctrl": [1.0, 2, 3, 4], "T1": [NAN] * 4, "T2": [2.0, 3, 4, 6]})


@pytest.mark.parametrize("kind", ["box", "violin", "histogram", "stacked histogram"])
def test_statistics_plots_name_the_columns_without_values(tg_app: tg.Session, kind: str) -> None:
    """R11-regr10-4 (a)"""
    t = _with_gap(tg_app)
    cols = ["x", "ctrl", "T1", "T2"]
    if kind == "stacked histogram":
        g, said = _made(lambda: tg_app.plot_histogram(t, cols, stacked=True))
        layers = g.inspect()["layers"]
        assert [len(layer["curves"]) for layer in layers] == [1, 1]
        assert [layer["axes"]["x"]["title"] for layer in layers] == ["ctrl", "T2"]
    else:
        g, said = _made(lambda: getattr(tg_app, "plot_" + kind)(t, cols))
        assert len(_layer(g)["curves"]) == 2
    assert "'T1'" in said and "'x'" in said and "'ctrl'" not in said and "'T2'" not in said


def test_clone_leaves_out_columns_without_values(tg_app: tg.Session) -> None:
    """R11-regr10-4 (b): a legend entry, or a whole graph, without any point."""
    x = [1.0, 2, 3]
    t = tg_app.create_table({"x": x, "a": x, "b": x, "ea": [0.1] * 3})
    u = tg_app.create_table({"x": x, "a": [NAN] * 3, "b": x, "ea": [0.1] * 3})
    before = len(tg_app.list_windows())
    both = tg_app.plot_xy(t, "x", ["a", "b"], y_err_cols=["ea", None])
    res, said = _made(lambda: both.batch_clone([u]))
    layer = _layer(tg.GraphProxy(tg_app, res["cloned_graphs"][0]))
    assert [c["y_column"] for c in layer["curves"]] == [f"{u.name}_b"]
    assert "'a'" in said and u.name in said and "no points" in said and "no column" not in said

    for make in (
        lambda: tg_app.plot_xy(t, "x", ["a"], y_err_cols=["ea"]),
        lambda: tg_app.plot_box(t, ["a"]),
        lambda: tg_app.plot_histogram(t, ["a"]),
        lambda: tg_app.plot_bars(t, "x", ["a"]),
    ):
        g = make()
        before = len(tg_app.list_windows())
        res, said = _made(lambda g=g: g.batch_clone([u]))
        assert res["cloned_graphs"] == [] and "no graph was made" in said and "'a'" in said
        assert len(tg_app.list_windows()) == before
        with pytest.raises(tg.RpcError, match="no points"):
            tg_app.call("graph.batch_clone", graph=g.name, table=u.name)


# --------------------------------------------------------------------------- 3D bars


def _z_range(app: tg.Session, g: tg.GraphProxy) -> List[float]:
    info = app.call("graph.get_info", graph=g.name)
    return [info["z_min"], info["z_max"]]


@pytest.mark.parametrize(
    "z, want", [([100, 101, 102], [0, 102]), ([-6, -3, -1], [-6, 0]), ([-2, 1, 3], [-2, 3])]
)
def test_3d_bars_have_0_on_the_axis(tg_app: tg.Session, tmp_path: Path, z: List[float], want: Any) -> None:
    """R11-chartzoo-8: the bar of the smallest value had no height."""
    tg_app.new_project(force=True)
    t = tg_app.create_table({"x": [1.0, 2, 3], "y": [1.0, 1, 1], "z": [float(v) for v in z]})
    own = [min(z), max(z)]
    g = tg_app.plot_3d_xyz(t, 0, 1, 2, style="bars")
    assert _z_range(tg_app, g) == want
    g.set_3d_options(style="scatter")
    assert _z_range(tg_app, g) == own  # points need no 0
    g.set_3d_options(style="bars")
    assert _z_range(tg_app, g) == want
    t.set_cell(1, 2, 200.0)
    assert _z_range(tg_app, g) == [want[0], 200]
    t.set_cell(1, 2, float(z[1]))

    g.set_3d_options(z_range=[-10, 150])  # the one of the user
    for style in ("scatter", "bars"):
        g.set_3d_options(style=style)
        assert _z_range(tg_app, g) == [-10, 150]
    g.set_3d_options(z_range="auto")
    assert _z_range(tg_app, g) == want

    m = tg_app.create_matrix(data=[[float(v) for v in z], [float(v) for v in z]])
    assert _z_range(tg_app, tg_app.plot_3d_matrix(m, style="bars")) == want
    assert _z_range(tg_app, tg_app.plot_3d_matrix(m)) == own

    path = tmp_path / "bars.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path))
    assert _z_range(tg_app, tg.GraphProxy(tg_app, g.name)) == want


def _bar_heights(g: tg.GraphProxy, path: Path) -> List[int]:
    """Height in px of the coloured part of each third of the picture (no colour legend)."""
    from PIL import Image

    g.export(str(path), dpi=100)
    im = Image.open(path).convert("RGB")
    px = im.load()
    columns: List[int] = []
    for x in range(im.width):
        rows = [y for y in range(im.height) if max(px[x, y]) - min(px[x, y]) > 60]
        columns.append(rows[-1] - rows[0] + 1 if rows else 0)
    bars: List[int] = []
    for before, now in zip([0] + columns, columns + [0]):
        if now and not before:
            bars.append(0)
        if now:
            bars[-1] = max(bars[-1], now)
    return bars


def test_3d_bars_start_at_0(tg_app: tg.Session, tmp_path: Path) -> None:
    def heights(z: List[float], **options: Any) -> List[int]:
        t = tg_app.create_table({"x": [1.0, 2, 3], "y": [1.0, 1, 1], "z": z})
        g = tg_app.plot_3d_xyz(t, 0, 1, 2, style="bars")
        g.set_3d_options(legend=False, **options)
        return _bar_heights(g, tmp_path / "b.png")

    a, b, c = heights([100.0, 101.0, 102.0])
    assert min(a, b, c) > 0.7 * max(a, b, c)
    a, b, c = heights([-6.0, -3.0, -1.0])
    assert a > 1.5 * b > 3 * c / 2 and a > 3 * c
    a, b, c = heights([-3.0, 1.0, 3.0])
    assert a > 2 * b and c > 2 * b
    # a range of the user: the part of the bar inside it is drawn
    a, b, c = heights([-30.0, 1.0, 3.0], z_range=[-3.0, 3.0])
    assert a > 2 * b and c > 2 * b
    assert len(heights([1.0, 5.0, 9.0], z_range=[3.0, 9.0])) == 2

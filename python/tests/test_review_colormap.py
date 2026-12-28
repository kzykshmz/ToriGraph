"""Live regressions for colour maps, style presets and tick labels (independent review)."""

from __future__ import annotations

import re
from pathlib import Path
from typing import Any, Dict, List

import pytest
import torigraph as tg

pytest.importorskip("numpy")
pytest.importorskip("PIL")

import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

STYLE_PRESETS = ("isij_85mm", "journal_2col_175mm", "lab_slide_83mm", "slide_28pt")
XYZ = {"x": [1, 2, 3, 4], "y": [1, 3, 2, 4], "z": [1, 50, 20, 100], "y3": [10, 20, 30, 25]}


def _axes(g: tg.GraphProxy, layer: int = 0) -> Dict[str, Any]:
    return g.info()["layers"][layer]["axes"]


def _range(g: tg.GraphProxy, axis: str, layer: int = 0) -> List[float]:
    a = _axes(g, layer)[axis]
    return [round(a["min"], 6), round(a["max"], 6)]


def _reopen(app: tg.Session, g: tg.GraphProxy, path: Path) -> tg.GraphProxy:
    app.save_project(path)
    app.open_project(path, force=True)
    return app.graph(g.name)


def _heatmap(app: tg.Session) -> tg.GraphProxy:
    app.new_project(force=True)
    return app.plot_matrix(app.create_matrix([[1.0, 2, 3], [4, 5, 6], [7, 8, 9]]))


def _scatter(app: tg.Session) -> tg.GraphProxy:
    app.new_project(force=True)
    return app.plot_color_scatter(app.create_table(XYZ, name="T"), "x", "y", "z")


def _y_tick_labels(g: tg.GraphProxy, path: Path) -> List[str]:
    """Labels of the left axis: the numbers of the SVG sharing the smallest x position."""
    g.export(path)
    return re.findall(r">([-\d.e+]+)</text>", path.read_text(encoding="utf-8"))


# --- R2-roundtrip-2: the colour bar owns its axis -------------------------------------------


@pytest.mark.parametrize("make", [_heatmap, _scatter])
def test_right_axis_of_color_bar_refuses_curves(tg_app: tg.Session, make: Any) -> None:
    g = make(tg_app)
    if make is _heatmap:
        tg_app.create_table(XYZ, name="T")
    before = _range(g, "right")
    n = len(g.info()["layers"][0]["curves"])
    with pytest.raises(tg.ToriGraphError, match="color bar"):
        g.add_curve("T", "y3", x_col="x", right_axis=True)
    assert _range(g, "right") == before
    assert len(g.info()["layers"][0]["curves"]) == n

    g.add_curve("T", "y3", x_col="x")
    with pytest.raises(tg.ToriGraphError, match="color bar"):
        g.set_curve_style(curve="T_y3", y_axis="right")
    assert _range(g, "right") == before
    assert g.info()["layers"][0]["curves"][n]["y_axis"] != "right"


def test_color_bar_refuses_axis_used_by_curve(tg_app: tg.Session) -> None:
    app = tg_app
    g = _heatmap(app)
    app.create_table(XYZ, name="T")
    g.set_colorbar(visible=False)
    g.add_curve("T", "y3", x_col="x", right_axis=True)
    before = _range(g, "right")
    # other colour settings stay possible without bringing the bar back
    g.set_colorbar(palette="viridis")
    assert _range(g, "right") == before
    with pytest.raises(tg.ToriGraphError, match="color bar"):
        g.set_colorbar(visible=True)
    assert _range(g, "right") == before

    d = app.plot_xy(app.table("T"), "x", ["y"])
    d.add_curve("T", "y3", x_col="x", right_axis=True)
    before = _range(d, "right")
    with pytest.raises(tg.ToriGraphError, match="show_colorbar"):
        app.call("plot.color_scatter", graph=d.name, table="T", x="x", y="y", z="z")
    assert _range(d, "right") == before
    app.call(
        "plot.color_scatter", graph=d.name, table="T", x="x", y="y", z="z", show_colorbar=False
    )
    assert _range(d, "right") == before


def test_older_project_with_curve_on_color_bar_axis_keeps_the_bar(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """Earlier versions could save such a graph: opening or cloning it does not drop the bar."""
    app = tg_app
    app.new_project(force=True)
    t = app.create_table(XYZ, name="T")
    g = app.plot_color_scatter(t, "x", "y", "z", show_colorbar=False)
    g.add_curve("T", "y3", x_col="x", right_axis=True)
    path = tmp_path / "old.sciprj"
    app.save_project(path)
    text = path.read_text(encoding="utf-8")
    assert text.count('cb="0"') == 1
    path.write_text(text.replace('cb="0"', 'cb="1"'), encoding="utf-8")
    app.open_project(path, force=True)
    g = app.graph(g.name)
    for graph in (g, app.graph(app.clone_window(g)["name"])):
        assert _range(graph, "right") == [min(XYZ["z"]), max(XYZ["z"])]


# --- R2-roundtrip-3: colour bar titles ------------------------------------------------------


@pytest.mark.parametrize("title", ["t & u", "I (a.u.) > 0", "a &amp; b", "x < 5 & y"])
def test_color_bar_title_survives_undo_clone_and_reopen(
    tg_app: tg.Session, tmp_path: Path, title: str
) -> None:
    g = _heatmap(tg_app)
    g.set_axis(axis="right", title=title)
    g.set_axis(axis="x", title="q")
    assert _axes(g)["right"]["title"] == title
    tg_app.undo(graph=g)
    assert _axes(g)["right"]["title"] == title
    clone = tg_app.graph(tg_app.clone_window(g)["name"])
    assert _axes(clone)["right"]["title"] == title
    for k in range(2):
        g = _reopen(tg_app, g, tmp_path / f"t{k}.sciprj")
        assert _axes(g)["right"]["title"] == title


@pytest.mark.parametrize("make", [_heatmap, _scatter])
def test_color_bar_title_set_on_axis_replaces_stored_title(
    tg_app: tg.Session, tmp_path: Path, make: Any
) -> None:
    """The stored colour bar title came back over a title typed on the axis."""
    g = make(tg_app)
    if make is _heatmap:
        g.set_colorbar(title="old")
    g.set_axis(axis="right", title="new & better")
    g = _reopen(tg_app, g, tmp_path / "t.sciprj")
    assert _axes(g)["right"]["title"] == "new & better"


# --- R2-roundtrip-8: hidden colour bar ------------------------------------------------------


@pytest.mark.parametrize("make", [_heatmap, _scatter])
def test_hidden_color_bar_stays_hidden(tg_app: tg.Session, tmp_path: Path, make: Any) -> None:
    g = make(tg_app)
    ticks = _axes(g)["right"]["ticks_style"]
    g.set_axis(axis="right", enabled=False)
    g.set_axis(axis="x", title="q")
    tg_app.undo(graph=g)
    assert _axes(g)["right"]["enabled"] is False
    clone = tg_app.graph(tg_app.clone_window(g)["name"])
    assert _axes(clone)["right"]["enabled"] is False
    g = _reopen(tg_app, g, tmp_path / "h.sciprj")
    assert _axes(g)["right"]["enabled"] is False
    # switched on again it is the same colour bar as before
    g.set_axis(axis="right", enabled=True)
    assert _axes(g)["right"]["enabled"] is True
    assert _axes(g)["right"]["ticks_style"] == ticks


def test_set_colorbar_visible_shows_bar_hidden_by_axis(tg_app: tg.Session) -> None:
    g = _heatmap(tg_app)
    g.set_axis(axis="right", enabled=False)
    g.set_colorbar(visible=True)
    assert _axes(g)["right"]["enabled"] is True


# --- R2-render-1 / -9: style presets --------------------------------------------------------


@pytest.mark.parametrize("preset", STYLE_PRESETS)
def test_style_preset_keeps_broken_axis_range(tg_app: tg.Session, preset: str) -> None:
    tg_app.new_project(force=True)
    v = list(range(101))
    for axis in ("x", "y"):
        g = tg_app.plot_xy({"x": v, "y": v}, "x", ["y"])
        g.set_axis_break(axis, start=20, end=80)
        before = _range(g, axis)
        g.apply_style_preset(preset)
        assert _range(g, axis) == before
        brk = _axes(g)[axis]["axis_break"]
        assert (brk["enabled"], brk["start"], brk["end"]) == (True, 20, 80)


@pytest.mark.parametrize("preset", STYLE_PRESETS)
def test_style_preset_keeps_shared_axis_labels_hidden(
    tg_app: tg.Session, tmp_path: Path, preset: str
) -> None:
    app = tg_app
    app.new_project(force=True)

    def labels(g: tg.GraphProxy, col: int) -> List[List[str]]:
        p = tmp_path / "s.sciprj"
        app.save_project(p, snapshot=True)
        text = p.read_text(encoding="utf-8")
        text = text[text.index("\n" + g.name + "\t") :]
        return [m.split("\t")[col] for m in re.findall(r"EnabledTickLabels\t([^\n]*)", text)[:2]]

    for kw, col in (({"share_x": True, "rows": 2, "cols": 1}, 2),
                    ({"share_y": True, "rows": 1, "cols": 2}, 0)):
        a = app.plot_xy({"x": [1, 2, 3], "y": [1, 2, 3]}, "x", ["y"])
        b = app.plot_xy({"x": [1, 2, 3], "y": [2, 4, 6]}, "x", ["y"])
        g = app.merge_graphs([a, b], cols=kw["cols"])
        g.arrange_layers(**kw)
        before = labels(g, col)
        assert sorted(before) == ["0", "1"]
        g.apply_style_preset(preset)
        assert labels(g, col) == before


# --- R2-render-2: tick labels of a narrow range ---------------------------------------------


@pytest.mark.parametrize(
    "base,step", [(1000, 0.001), (60000, 0.5), (60000, 0.2), (25000, 0.05), (1000, 1e-7)]
)
def test_tick_labels_of_narrow_range_are_correct(
    tg_app: tg.Session, tmp_path: Path, base: float, step: float
) -> None:
    tg_app.new_project(force=True)
    g = tg_app.plot_xy({"x": list(range(7)), "y": [base + i * step for i in range(7)]}, "x", ["y"])
    ticks = g.inspect()["layers"][0]["axes"]["y"]["major_ticks"]
    texts = _y_tick_labels(g, tmp_path / "n.svg")
    shown = {float(t) for t in texts if abs(float(t) - base) < 100 * step + 1e-9 * base}
    gap = min(b - a for a, b in zip(ticks, ticks[1:]))
    for t in ticks:
        assert min((abs(s - t) for s in shown), default=9e9) < 0.01 * gap, (t, texts)


# --- R2-render-3: colour bar of the colour-mapped scatter -----------------------------------


@pytest.mark.parametrize("preset", ["", "isij_85mm"])
@pytest.mark.parametrize("make", [_heatmap, _scatter])
def test_color_bar_frame_encloses_gradient(
    tg_app: tg.Session, tmp_path: Path, make: Any, preset: str
) -> None:
    g = make(tg_app)
    g.set_colorbar(palette="viridis") if make is _heatmap else None
    if preset:
        g.apply_style_preset(preset)
    g.export(tmp_path / "c.png", dpi=300)
    im = np.asarray(Image.open(tmp_path / "c.png").convert("RGB")).astype(int)
    sat = im.max(axis=2) - im.min(axis=2)
    dark = im.max(axis=2) < 90
    rows = np.where(dark.mean(axis=1) > 0.4)[0]
    mid = slice(rows[0] + 20, rows[-1] - 20)
    lines = np.where((dark & (sat < 20))[mid].mean(axis=0) > 0.9)[0]
    groups = np.split(lines, np.where(np.diff(lines) > 1)[0] + 1)
    assert len(groups) == 4, [list(q) for q in groups]  # plot frame and colour bar frame
    left, right = groups[2][-1], groups[3][0]
    coloured = np.where((sat[mid] > 50).mean(axis=0) > 0.9)[0]
    coloured = coloured[coloured > groups[1][-1]]
    assert coloured.min() > left - 1 and coloured.max() < right + 1
    # no white strip inside the frame
    assert coloured.min() - left <= 3 and right - coloured.max() <= 3


# --- R2-render-10: heatmap position ---------------------------------------------------------


@pytest.mark.parametrize("n", [8, 60])
@pytest.mark.parametrize("axis", ["x", "y"])
def test_heatmap_color_matches_axis_position(
    tg_app: tg.Session, tmp_path: Path, n: int, axis: str
) -> None:
    tg_app.new_project(force=True)
    z = np.tile(np.arange(n) / (n - 1), (n, 1))
    m = tg_app.create_matrix((z if axis == "x" else z.T).tolist())
    m.set_coordinates(0, n - 1, 0, n - 1)
    g = tg_app.plot_matrix(m, style="grayscale")
    g.apply_style_preset("isij_85mm")
    g.export(tmp_path / "r.png", dpi=600)
    im = np.asarray(Image.open(tmp_path / "r.png").convert("L")).astype(float)
    rows = np.where((im < 40).mean(axis=1) > 0.45)[0]
    cols = np.where((im < 40).mean(axis=0) > 0.45)[0]
    r0, r1, c0 = rows[0], rows[-1], cols[0]
    c1 = c0 + (r1 - r0)
    if axis == "x":
        p, t = im[(r0 + r1) // 2, c0 : c1 + 1] / 255, np.linspace(0, 1, c1 - c0 + 1)
    else:
        p, t = im[r0 : r1 + 1, (c0 + c1) // 2] / 255, np.linspace(1, 0, r1 - r0 + 1)
    k = slice(len(p) // 5, 4 * len(p) // 5)
    slope, offset = np.polyfit(t[k], p[k], 1)
    assert abs(slope * 0.5 + offset - 0.5) * (n - 1) < 0.05  # in cells


@pytest.mark.parametrize("preset", ["", "isij_85mm"])
def test_hidden_color_bar_leaves_a_plain_frame(tg_app: tg.Session, preset: str) -> None:
    """The right side kept the numbers and the title of the bar, and the map did not fill the frame."""
    g = _heatmap(tg_app)
    if preset:
        g.apply_style_preset(preset)
    g.set_colorbar(title="Hardness", visible=True)
    shown = _axes(g)["right"]
    assert shown["title"] == "Hardness" and shown["enabled"]
    g.set_colorbar(visible=False)
    assert _axes(g)["right"]["title"] == ""
    assert _range(g, "right") == _range(g, "y")  # a line of the frame with the ticks of the left axis
    g.set_colorbar(visible=True)
    assert _axes(g)["right"]["title"] == "Hardness"
    assert _range(g, "right") == [shown["min"], shown["max"]]

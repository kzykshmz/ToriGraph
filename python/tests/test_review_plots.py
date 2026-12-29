"""Regression tests for plots, panel sharing and the command line of ToriGraph."""

from __future__ import annotations

import math
import os
import random
import re
import subprocess
import warnings
from pathlib import Path
from typing import Any, Dict, Iterator, List, Tuple

import pytest

import torigraph as tg


def _axis(app: tg.Session, graph: str, axis: str, layer: int = 0) -> Tuple[float, float]:
    ax = app.call("graph.get_info", graph=graph)["layers"][layer]["axes"][axis]
    return ax["min"], ax["max"]


# --------------------------------------------------------------------------- polar style


def _polar(app: tg.Session, tmp_path: Path, tag: str, **kw: Any) -> Tuple[tg.GraphProxy, bytes]:
    tbl = app.create_table({"th": list(range(0, 360, 15)), "r": [2.0] * 12 + [1.0] * 12})
    g = app.plot_polar(tbl, 0, 1, **kw)
    out = tmp_path / f"{tag}.png"
    g.export(str(out), dpi=100)
    return g, out.read_bytes()


def test_plot_polar_style(tg_app: tg.Session, tmp_path: Path) -> None:
    default, default_png = _polar(tg_app, tmp_path, "default")
    _, line = _polar(tg_app, tmp_path, "line", style="line")
    scatter_graph, scatter = _polar(tg_app, tmp_path, "scatter", style="scatter")
    both_graph, both = _polar(tg_app, tmp_path, "both", style="line_symbol")
    assert default_png == line  # the default is the plain line
    assert len({line, scatter, both}) == 3
    assert "style='line'" in default.to_python()["code"]
    assert "style='scatter'" in scatter_graph.to_python()["code"]
    assert "style='line_symbol'" in both_graph.to_python()["code"]

    n = len(tg_app.call("app.list_windows")["windows"])
    for bad in ("no such style", "pie"):
        with pytest.raises(tg.ToriGraphError):
            tg_app.plot_polar(tg_app.create_table({"a": [1, 2], "b": [1, 2]}), 0, 1, style=bad)
        n += 1  # the table; no graph is left behind
        assert len(tg_app.call("app.list_windows")["windows"]) == n


# --------------------------------------------------------------------------- shared axes


def _panels(app: tg.Session, ys: List[List[float]], **kw: Any) -> List[tg.GraphProxy]:
    out = []
    for y in ys:
        tbl = app.create_table({"x": list(range(len(y))), "y": y})
        out.append(app.plot_xy(tbl, 0, 1, **kw))
    return out


def test_share_y_uses_one_range(tg_app: tg.Session) -> None:
    a, b = _panels(tg_app, [[0, 1, 2, 3, 4, 5], [0, 2, 4, 6, 8, 10]])
    m = tg_app.merge_graphs([a, b], cols=2)
    assert _axis(tg_app, m.name, "y", 0) != _axis(tg_app, m.name, "y", 1)
    res = m.arrange_layers(rows=1, cols=2, share_y=True)
    assert "warnings" not in res
    lo, hi = _axis(tg_app, m.name, "y", 0)
    assert (lo, hi) == _axis(tg_app, m.name, "y", 1)
    assert lo <= 0 and hi >= 10


def test_share_x_is_per_column(tg_app: tg.Session) -> None:
    ys = [[1.0] * 3 + [2.0], [1.0] * 9 + [2.0], [1.0] * 19 + [2.0], [1.0] * 39 + [2.0]]
    m = tg_app.merge_graphs(_panels(tg_app, ys), rows=2, cols=2)
    m.arrange_layers(rows=2, cols=2, share_x=True)
    xs = [_axis(tg_app, m.name, "x", i) for i in range(4)]
    assert xs[0] == xs[2] and xs[1] == xs[3] and xs[0] != xs[1]


def test_merge_hide_inner_axes_uses_one_range(tg_app: tg.Session) -> None:
    a, b = _panels(tg_app, [[0, 1, 2, 3, 4, 5], [0, 2, 4, 6, 8, 10]])
    res = tg_app.call("graph.merge_graphs", graphs=[a.name, b.name], cols=2, hide_inner_axes=True)
    assert _axis(tg_app, res["name"], "y", 0) == _axis(tg_app, res["name"], "y", 1)


def test_unlike_axes_are_not_shared(tg_app: tg.Session, tmp_path: Path) -> None:
    a, b = _panels(tg_app, [[1, 2, 3, 4, 5], [1, 10, 100, 1000, 10000]])
    b.set_axis("y", scale="log10")
    m = tg_app.merge_graphs([a, b], cols=2)
    before = [_axis(tg_app, m.name, "y", i) for i in range(2)]
    res = m.arrange_layers(rows=1, cols=2, share_y=True)
    assert [_axis(tg_app, m.name, "y", i) for i in range(2)] == before
    assert any("cannot share" in w for w in res["warnings"])


# --------------------------------------------------------------------------- page shape


@pytest.mark.parametrize("kind", ["polar", "ternary", "pole"])
def test_two_column_preset_keeps_circles_round(tg_app: tg.Session, tmp_path: Path, kind: str) -> None:
    if kind == "polar":
        g, _ = _polar(tg_app, tmp_path, "round")
    elif kind == "ternary":
        t = tg_app.create_table({"a": [20, 50, 30], "b": [30, 25, 30], "c": [50, 25, 40]})
        g = tg_app.plot_ternary(t, 0, 1, 2)
    else:
        rows = [(a, b, 1 + a * 0.01) for a in range(0, 91, 10) for b in range(0, 360, 10)]
        t = tg_app.create_table(dict(zip("abI", map(list, zip(*rows)))))
        g = tg_app.plot_pole_figure(t, "a", "b", "I")
    g.apply_style_preset("journal_2col_175mm")
    assert tg_app.call("graph.get_info", graph=g.name)["aspect_ratio"] == pytest.approx(1.0)


# --------------------------------------------------------------------------- bars, titles


def test_auto_layout_keeps_bars_on_zero(tg_app: tg.Session) -> None:
    t = tg_app.create_table(
        {
            "cat": ["AAAA", "BBBB", "CCCC"],
            "LongSeriesNameOne": [95.0, 98.0, 99.0],
            "LongSeriesNameTwo": [99.0, 97.0, 98.0],
        }
    )
    res = tg_app.call("plot.xy", table=t.name, x_col=0, y_cols=[1, 2], style="vertical_bars")
    g = tg_app.graph(res["name"])
    g.apply_style_preset("lab_slide_83mm")
    assert _axis(tg_app, g.name, "y")[0] == 0
    g.auto_layout()
    assert _axis(tg_app, g.name, "y")[0] == 0


def test_qq_title_names_the_column_not_a_unit(tg_app: tg.Session) -> None:
    t = tg_app.create_table({"A": [0.1, 0.5, -0.4, 1.2, -1.0]})
    res = tg_app.call("plot.qq", table=t.name, col=0)
    g = tg_app.graph(res["name"])
    g.apply_style_preset("isij_85mm")
    info: Dict[str, Any] = tg_app.call("graph.get_info", graph=g.name)
    title = info["layers"][0]["axes"]["y"]["title"]
    assert "Sample Quantiles" in title and "A" in title
    assert "/" not in title.replace("</", "")


def test_strain_rate_sample_uses_superscripts(tg_app: tg.Session) -> None:
    res = tg_app.load_sample_dataset("strain_rate_flow_stress")
    text = tg_app.call("graph.get_info", graph=res["graph"])["layers"][0]["legend_text"]
    assert "10<sup>-3</sup> s<sup>-1</sup>" in text
    assert "^" not in text


# --------------------------------------------------------------------------- 3D export and page fit

Image = pytest.importorskip("PIL.Image")
ImageChops = pytest.importorskip("PIL.ImageChops")


@pytest.fixture(scope="session")
def _software_3d(request: pytest.FixtureRequest, torigraph_exe: Path) -> Iterator[tg.Session]:
    if os.environ.get("QT_OPENGL") == "software":
        yield request.getfixturevalue("tg_app")
        return
    with pytest.MonkeyPatch.context() as env:
        env.setenv("QT_OPENGL", "software")
        with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
            yield app


@pytest.fixture(scope="session")
def _driver_3d(
    _software_3d: tg.Session, torigraph_exe: Path, tmp_path_factory: pytest.TempPathFactory
) -> Iterator[tg.Session]:
    with pytest.MonkeyPatch.context() as env:
        env.delenv("QT_OPENGL", raising=False)
        env.delenv("QT_OPENGL_DLL", raising=False)
        with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
            tmp = tmp_path_factory.mktemp("renderer")
            a, b = (_export3d(_plot3d(x, "surface"), tmp, whole=True) for x in (_software_3d, app))
            if a.size == b.size and _differing(a, b) == 0:
                pytest.skip("no usable OpenGL driver here: 3D graphs tested with the software renderer only")
            yield app


@pytest.fixture(params=["software", "driver"])
def app_3d(request: pytest.FixtureRequest) -> tg.Session:
    """ToriGraph with each way to draw 3D graphs: the software picture, which the test scripts
    select with QT_OPENGL=software, and the OpenGL driver of the machine, which users get."""
    return request.getfixturevalue("_software_3d" if request.param == "software" else "_driver_3d")


STYLES_3D = ["surface", "m_scatter", "m_bars", "scatter", "bars", "trajectory", "ribbon", "function"]


def _plot3d(app: tg.Session, style: str, sx: float = 1.0, sz: float = 1.0) -> tg.GraphProxy:
    """x, y = 0..4 (times sx), z = 1..9 (times sz) in the given 3D style."""
    if style in ("surface", "m_scatter", "m_bars"):
        cells = [[(1.0 + r + c) * sz for c in range(5)] for r in range(5)]
        m = app.create_matrix(data=cells, x_min=0.0, x_max=4 * sx, y_min=0.0, y_max=4 * sx)
        return app.plot_3d_matrix(m, style=style.replace("m_", ""))
    if style == "function":
        return app.plot_3d_function(f"(1+(x+y)/{sx!r})*{sz!r}", 0.0, 4 * sx, 0.0, 4 * sx)
    x = [i / 5 for i in range(21)]
    t = app.create_table({"x": [v * sx for v in x], "y": [v * sx for v in x], "z": [(1 + 2 * v) * sz for v in x]})
    if style == "ribbon":  # Y is not used by this style
        return app.plot_3d_xyz(t, 0, 0, 2, style=style)
    return app.plot_3d_xyz(t, 0, 1, 2, style=style)


def _export3d(g: tg.GraphProxy, tmp_path: Path, whole: bool = False) -> Any:
    """The exported figure, without the colour bar at the right unless whole."""
    out = tmp_path / "g3.png"
    g.export(str(out), dpi=96)
    im = Image.open(out).convert("RGB")
    im.load()
    return im if whole else im.crop((0, 0, int(im.width * 0.78), im.height))


def _data_mask(im: Any) -> Any:
    """255 where the picture has a colour of the default map (blue to red): data."""
    r, g, b = im.split()
    strong = ImageChops.add(r, b, scale=2).point(lambda v: 255 if v > 112 else 0)
    return ImageChops.darker(strong, g.point(lambda v: 255 if v < 80 else 0))


def _above_floor(im: Any) -> Any:
    """255 where the colour of the data is that of a value well above the bottom of the range."""
    r, g, _ = im.split()
    return ImageChops.darker(_data_mask(im), ImageChops.subtract(r, g).point(lambda v: 255 if v > 45 else 0))


def _box(im: Any) -> Any:
    """The part of the picture with black lines: the box with its numbers and labels."""
    return im.convert("L").point(lambda v: 255 if v < 60 else 0).getbbox()


def _line_mask(g: tg.GraphProxy, tmp_path: Path) -> Any:
    """_data_mask of a trajectory, which the OpenGL driver draws in the (black) mesh colour."""
    g.set_3d_options(coord_style="none")
    im = _export3d(g, tmp_path)
    g.set_3d_options(coord_style="box")
    return im.convert("L").point(lambda v: 255 if v < 160 else 0)


def _data3d(g: tg.GraphProxy, tmp_path: Path, style: str, driver: bool) -> Any:
    return _line_mask(g, tmp_path) if driver and style == "trajectory" else _data_mask(_export3d(g, tmp_path))


def _count(mask: Any) -> int:
    return int(mask.histogram()[255])


def _differing(a: Any, b: Any) -> int:
    return _count(ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0))


def test_fit_layers_to_page_refits_a_fixed_frame(tg_app: tg.Session, tmp_path: Path) -> None:
    def width(g: tg.GraphProxy) -> int:
        """Width of everything drawn on the page (px)."""
        g.export(str(tmp_path / "fit.png"), dpi=100)
        with Image.open(tmp_path / "fit.png") as im:
            box = im.convert("L").point(lambda v: 255 if v < 128 else 0).getbbox()
        return int(box[2] - box[0])

    for fit in (lambda g: g.fit_layers_to_page(), lambda g: g.arrange_layers(1, 1, fit=True)):
        g = tg_app.plot_xy(tg_app.create_table({"x": [1, 2, 3], "y": [1, 2, 3]}), 0, 1)
        g.apply_style_preset("isij_85mm")
        g.set_page_size(170, 170, "mm")
        before = width(g)
        fit(g)
        assert width(g) > 1.5 * before


@pytest.mark.parametrize("style", STYLES_3D)
def test_3d_export_does_not_depend_on_the_magnitude(
    app_3d: tg.Session, tmp_path: Path, style: str, request: pytest.FixtureRequest
) -> None:
    driver = "driver" in request.node.callspec.id
    ref = _data3d(_plot3d(app_3d, style), tmp_path, style, driver)
    size = _count(ref)
    assert size > 40
    for scale in (1e-15, 1e6) if driver else (1e-15, 1e-12, 1e-6, 1e6, 1e12, 1e15):
        for sx, sz in ((scale, 1.0), (1.0, scale)):
            mask = _data3d(_plot3d(app_3d, style, sx, sz), tmp_path, style, driver)
            # The numbers at the axes have other widths, which moves the box a little: compare the size.
            box, ref_box = mask.getbbox(), ref.getbbox()
            assert box, (sx, sz)
            assert 0.8 * size < _count(mask) < 1.25 * size, (sx, sz)
            for i in (0, 1):
                assert abs((box[i + 2] - box[i]) - (ref_box[i + 2] - ref_box[i])) < 40, (sx, sz)


@pytest.mark.parametrize("style", STYLES_3D)
def test_3d_ranges_limit_the_exported_data(
    app_3d: tg.Session, tmp_path: Path, style: str, request: pytest.FixtureRequest
) -> None:
    driver = "driver" in request.node.callspec.id
    g = _plot3d(app_3d, style)
    g.set_3d_options(z_range=[3.0, 6.0], x_range=[1.0, 3.0], legend=False)
    box = _box(_export3d(g, tmp_path, whole=True))
    data = _data3d(g, tmp_path, style, driver).getbbox()
    # The box is the black part of the picture; data stay inside of it (points have a radius).
    assert data and data[0] >= box[0] - 8 and data[1] >= box[1] - 8
    assert data[2] <= box[2] + 8 and data[3] <= box[3] + 8

    # A range wider than the data moves the data away from the ends of the box.
    g = _plot3d(app_3d, style)
    full = _data3d(g, tmp_path, style, driver).getbbox()
    g.set_3d_options(z_range=[-40.0, 50.0])
    wide = _data3d(g, tmp_path, style, driver).getbbox()
    if style in ("m_bars", "bars"):  # they stand on the floor
        assert wide[1] > full[1]
    else:
        assert wide[3] - wide[1] < 0.8 * (full[3] - full[1])


def test_3d_ribbon_fills_the_y_range(app_3d: tg.Session, tmp_path: Path) -> None:
    areas = []
    for top in (1.0, 500.0, 0.01):
        t = app_3d.create_table({"x": list(range(11)), "z": [top * i / 10 for i in range(11)]})
        im = _export3d(app_3d.plot_3d_xyz(t, 0, 1, 1, style="ribbon"), tmp_path)
        areas.append(_count(_data_mask(im)))
    assert max(areas) < 1.2 * min(areas), areas


@pytest.mark.parametrize("style", ["surface", "bars", "scatter"])
def test_3d_missing_cell_is_a_hole(
    app_3d: tg.Session, tmp_path: Path, style: str, request: pytest.FixtureRequest
) -> None:
    def export(hole: bool) -> Any:
        cells = [[100.0 + c + 0.2 * r for c in range(12)] for r in range(12)]
        if hole:
            cells[5][5] = float("nan")
        return _data_mask(_export3d(app_3d.plot_3d_matrix(app_3d.create_matrix(data=cells), style=style), tmp_path))

    full, hole = export(False), export(True)
    assert hole.getbbox() == full.getbbox()  # no spike to z = 0
    # only what the missing cell had hidden (with the driver, also behind the black edges of a bar)
    assert _count(ImageChops.subtract(hole, full)) < (100 if "driver" in request.node.callspec.id else 60)
    if style != "bars":  # a missing bar can be hidden by the bars in front of it
        assert _count(ImageChops.subtract(full, hole)) > 10


def test_3d_function_undefined_region_is_not_drawn(app_3d: tg.Session, tmp_path: Path) -> None:
    g = app_3d.plot_3d_function("100+sqrt(x)", -1.0, 1.0, 0.0, 1.0)
    im = _export3d(g, tmp_path)
    data, box = _data_mask(im).getbbox(), _box(im)
    assert data[3] <= box[3] and data[0] > box[0] + 0.2 * (box[2] - box[0])


def test_3d_export_keeps_peaks_of_large_data(
    app_3d: tg.Session, tmp_path: Path, request: pytest.FixtureRequest
) -> None:
    driver = "driver" in request.node.callspec.id
    n = 5000
    for row in (2501, 2503, 4999):
        z = [1.0] * n
        z[0], z[row] = 0.0, 10.0
        t = app_3d.create_table({"x": [i / n for i in range(n)], "y": [i / n for i in range(n)], "z": z})
        for style in ("trajectory", "scatter", "bars", "ribbon"):
            col = 0 if style == "ribbon" else 1
            g = app_3d.plot_3d_xyz(t, 0, col, 2, style=style)
            if driver and style == "trajectory":  # not coloured by height: rows of the picture that it reaches
                box = _line_mask(g, tmp_path).getbbox()
                assert box[3] - box[1] > 150, row
                continue
            assert _count(_above_floor(_export3d(g, tmp_path))) > 0, (row, style)
    for cell in (100, 102, 103, 105):
        rows = [[1.0] * 200 for _ in range(200)]
        rows[0][0], rows[cell][cell] = 0.0, 10.0
        g = app_3d.plot_3d_matrix(app_3d.create_matrix(data=rows))
        if driver:  # its mesh lines are as wide as these cells and cover them
            g.set_3d_options(style="filled")
        assert _count(_above_floor(_export3d(g, tmp_path))) > 0, cell


def test_3d_options_take_effect_in_the_export(app_3d: tg.Session, tmp_path: Path) -> None:
    options: List[Dict[str, Any]] = [
        {"coord_style": "none"},
        {"coord_style": "frame"},
        {"mesh_line_width": 4},
        {"resolution": 2},
        {"zoom": 0.6},
        {"z_range": [0.0, 20.0]},
        {"x_range": [-2.0, 6.0]},
    ]
    base = _export3d(_plot3d(app_3d, "surface"), tmp_path)
    for opt in options:
        g = _plot3d(app_3d, "surface")
        g.set_3d_options(**opt)
        assert _differing(base, _export3d(g, tmp_path)) > 100, opt


def test_3d_zoom_is_relative_for_large_data(app_3d: tg.Session, tmp_path: Path) -> None:
    sizes = []
    for scale in (1.0, 1000.0):
        g = _plot3d(app_3d, "surface", scale, scale)
        g.set_3d_options(zoom=0.4)
        assert app_3d.call("graph.get_info", graph=g.name)["zoom"] == pytest.approx(0.4)
        sizes.append(_count(_data_mask(_export3d(g, tmp_path))))
    assert max(sizes) < 1.5 * min(sizes), sizes


def test_3d_range_outside_the_matrix_adds_no_data(app_3d: tg.Session, tmp_path: Path) -> None:
    cells = [[100.0 + r + c for c in range(6)] for r in range(6)]
    g = app_3d.plot_3d_matrix(app_3d.create_matrix(data=cells, x_min=0, x_max=5, y_min=0, y_max=5))
    g.set_3d_options(x_range=[-5.0, 10.0])
    info = app_3d.call("graph.get_info", graph=g.name)
    assert (info["z_min"], info["z_max"]) == pytest.approx((100.0, 110.0))
    # a range without any matrix cell
    g.set_3d_options(x_range=[20.0, 30.0], legend=False)
    assert _count(_data_mask(_export3d(g, tmp_path))) == 0


def test_3d_range_with_a_constant_column(app_3d: tg.Session, tmp_path: Path) -> None:
    x = [float(i) for i in range(11)]
    t = app_3d.create_table({"x": x, "y": [2.0] * 11, "z": [50 * v for v in x]})
    g = app_3d.plot_3d_xyz(t, 0, 1, 2, style="scatter")
    g.set_3d_options(x_range=[2.0, 6.0], z_range=[100.0, 300.0])
    info = app_3d.call("graph.get_info", graph=g.name)
    assert (info["x_min"], info["x_max"]) == pytest.approx((2.0, 6.0))
    assert info["y_min"] < 2.0 < info["y_max"]
    assert _count(_data_mask(_export3d(g, tmp_path))) > 40


def test_3d_ribbon_says_that_y_is_not_used(app_3d: tg.Session) -> None:
    t = app_3d.create_table({"x": [1, 2, 3], "y": [1, 5, 2], "c": [4, 4, 4], "z": [1, 2, 3]})
    with pytest.warns(UserWarning, match="y_col 'y' is not used"):
        app_3d.plot_3d_xyz(t, "x", "y", "z", style="ribbon")
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        app_3d.plot_3d_xyz(t, "x", "c", "z", style="ribbon")
        app_3d.plot_3d_xyz(t, "x", "y", "z", style="trajectory")


@pytest.mark.parametrize("style", ["surface", "bars", "ribbon", "function"])
def test_3d_range_keeps_the_proportions_of_the_box(app_3d: tg.Session, tmp_path: Path, style: str) -> None:
    def size(g: tg.GraphProxy) -> Tuple[int, int]:
        b = _box(_export3d(g, tmp_path))
        return b[2] - b[0], b[3] - b[1]

    g = _plot3d(app_3d, style)
    w, h = size(g)
    for opt in ({"z_range": [-400.0, 500.0]}, {"x_range": [1.0, 1.02]}, {"z_range": [2.0, 3.0], "x_range": [-90.0, 90.0]}):
        g.set_3d_options(**opt)
        new_w, new_h = size(g)  # with the numbers, which have other widths
        assert abs(new_w - w) < 0.25 * w and abs(new_h - h) < 0.15 * h, (opt, w, h, new_w, new_h)


def test_3d_scale_applies_to_the_range_of_the_same_call(app_3d: tg.Session, tmp_path: Path) -> None:
    images = []
    for calls in ([{"z_range": [0.0, 90.0], "scale": [1, 1, 0.02]}], [{"z_range": [0.0, 90.0]}, {"scale": [1, 1, 0.02]}]):
        g = _plot3d(app_3d, "surface")
        for opt in calls:
            g.set_3d_options(**opt)
        images.append(_export3d(g, tmp_path))
    assert _differing(*images) == 0


def test_3d_text_is_grey_and_exports_repeat(app_3d: tg.Session, tmp_path: Path) -> None:
    # Coloured fringes at the numbers differed with the text settings of Windows and from export to export.
    g = _plot3d(app_3d, "surface")
    first = _export3d(g, tmp_path)
    assert all(_differing(first, _export3d(g, tmp_path)) == 0 for _ in range(3))
    g.set_3d_options(x_range=[20.0, 30.0], legend=False)  # no data
    r, gr, b = _export3d(g, tmp_path, whole=True).split()
    assert ImageChops.lighter(ImageChops.difference(r, gr), ImageChops.difference(gr, b)).getextrema()[1] < 12


def test_3d_copy_of_a_graph_looks_the_same(app_3d: tg.Session, tmp_path: Path) -> None:
    """The frame of the colour bar had the line width left over from the previous picture."""
    g = _plot3d(app_3d, "surface")
    want = _export3d(g, tmp_path, whole=True)
    copy = app_3d.call("app.clone_window", name=g.name)
    got = _export3d(app_3d.graph(copy.get("name") or copy.get("window")), tmp_path, whole=True)
    assert _differing(want, got) == 0


@pytest.mark.parametrize("style", ["surface", "scatter"])
def test_3d_small_range_far_from_zero(app_3d: tg.Session, tmp_path: Path, style: str) -> None:
    sizes = []
    for offset in (0.0, 2460000.0, 1.7e9):  # Julian day, seconds since 1970
        x = [offset + i * 0.01 for i in range(11)]
        if style == "surface":
            cells = [[math.sin(r) * math.cos(c) for c in range(11)] for r in range(11)]
            m = app_3d.create_matrix(data=cells, x_min=x[0], x_max=x[-1], y_min=x[0], y_max=x[-1])
            g = app_3d.plot_3d_matrix(m)
        else:
            t = app_3d.create_table({"x": x, "z": [math.sin(i) for i in range(11)]})
            g = app_3d.plot_3d_xyz(t, 0, 0, 1, style=style)
        sizes.append(_count(_data_mask(_export3d(g, tmp_path))))
    assert max(sizes) < 1.2 * min(sizes), sizes


def test_3d_svg_shows_the_whole_picture(app_3d: tg.Session, tmp_path: Path) -> None:
    g = _plot3d(app_3d, "scatter")
    im = _export3d(g, tmp_path, whole=True)
    out = tmp_path / "g3.svg"
    g.export(str(out))
    svg = out.read_text(encoding="utf-8")
    view = [float(v) for v in re.search(r'viewBox="([^"]*)"', svg).group(1).split()]
    assert view[2] / view[3] == pytest.approx(im.width / im.height, rel=0.01)  # was turned: the colour bar was cut off
    if "<image" not in svg:
        assert min(float(r) for r in re.findall(r'<circle[^>]* r="([^"]*)"', svg)) > 1.5  # were specks


def test_3d_ribbon_uses_the_x_values(app_3d: tg.Session, tmp_path: Path) -> None:
    images = []
    for x in ([0.0, 1.0, 10.0], [0.0, 5.0, 10.0]):
        t = app_3d.create_table({"x": x, "z": [0.0, 1.0, 0.0]})
        images.append(_above_floor(_export3d(app_3d.plot_3d_xyz(t, 0, 1, 1, style="ribbon"), tmp_path)))
    near, middle = (im.crop((0, 0, im.width, 140)).getbbox() for im in images)  # the ridge
    assert middle[0] > near[0] + 25


def test_3d_constant_data_have_a_box(app_3d: tg.Session, tmp_path: Path) -> None:
    flat = app_3d.plot_3d_matrix(app_3d.create_matrix(data=[[5.0] * 5 for _ in range(5)]))
    point = app_3d.plot_3d_xyz(app_3d.create_table({"x": [3], "y": [4], "z": [5]}), 0, 1, 2, style="bars")
    b = _box(_export3d(_plot3d(app_3d, "surface"), tmp_path))
    for g in (flat, point):
        im = _export3d(g, tmp_path)
        box = _box(im)
        assert box[3] - box[1] > 0.8 * (b[3] - b[1]) and _count(_data_mask(im)) > 40


# --------------------------------------------------------------------------- stack offsets


def _stack_graph(app: tg.Session) -> Any:
    x = [0.05 * i for i in range(201)]
    peak = [100 * math.exp(-0.5 * ((v - 5) / 0.4) ** 2) + 5 for v in x]
    t = app.create_table({"x": x, "a": [2 * v + 1 for v in x], "b": [3 * v + 2 for v in x], "c": peak})
    return app.plot_xy(t, "x", ["a", "b", "c"])


@pytest.mark.parametrize(
    "offsets", [{"y_offset_pct": 15, "x_offset_pct": 5}, {"y_offset_pct": 15, "normalize": True}]
)
def test_stack_offsets_do_not_enter_the_analysis(
    tg_app: tg.Session, tmp_path: Path, offsets: Dict[str, Any]
) -> None:
    def results(g: Any) -> Dict[str, Any]:
        fit = tg_app.fit_linear(graph=g, curve=1, x_min=1.0, x_max=9.0)
        peak = tg_app.analyze_peaks(graph=g.name, curve=2)["peaks"][0]
        xrd = tg_app.analyze_xrd(graph=g, curve=2)["peaks"][0]
        return {
            "intercept": fit["intercept"],
            "slope": fit["slope"],
            "area": tg_app.integrate_curve(g, 1)["area"],
            "part": tg_app.integrate_curve(g, 1, x_min=2.0, x_max=8.0)["area"],
            "centre": peak["center"],
            "height": peak["height"],
            "two_theta": xrd["two_theta_deg"],
            "y(5)": tg_app.lookup_xy(graph=g, curve=2, x=5.0)["y"],
            "x(17)": tg_app.lookup_xy(graph=g, curve=1, y=17.0)["x_values"][0],
        }

    plain = results(_stack_graph(tg_app))
    assert plain["intercept"] == pytest.approx(2.0) and plain["area"] == pytest.approx(170.0)
    g = _stack_graph(tg_app)
    g.set_stack_offsets(**offsets)
    assert results(g) == pytest.approx(plain, rel=1e-6)

    # the fitted line lies on the shifted curve, also after saving and opening the project
    def curves(graph: Any) -> List[Dict[str, Any]]:
        info: Dict[str, Any] = tg_app.call("graph.get_info", graph=graph)
        return [c for c in info["layers"][0]["curves"]]

    drawn = curves(g.name)
    path = tmp_path / "stack.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path))
    again = curves(g.name)
    assert len(drawn) == len(again) > 3
    keys = ("x_min", "x_max", "y_min", "y_max")
    for before, after in zip(drawn, again):
        assert [after[k] for k in keys] == pytest.approx([before[k] for k in keys], abs=1e-6)
    line, source = drawn[3], drawn[1]
    slope = (source["y_max"] - source["y_min"]) / (source["x_max"] - source["x_min"])
    shift = source["y_min"] - slope * source["x_min"]
    assert line["y_min"] == pytest.approx(slope * line["x_min"] + shift, abs=1e-6)


# --------------------------------------------------------------------------- command line


def _run(exe: Path, *args: str) -> "subprocess.CompletedProcess[str]":
    env = dict(os.environ, TORIGRAPH_NO_OLE_REGISTER="1")
    return subprocess.run(
        [str(exe), "--headless", *args],
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )


@pytest.mark.parametrize("args", [["--lang=fr"], ["-l=zz"], ["--ui-style=foo"], ["--ui-style", "foo"]])
def test_invalid_option_value_exits_2(torigraph_exe: Path, tmp_path: Path, args: List[str]) -> None:
    script = tmp_path / "s.py"
    script.write_text("print('ran')\n", encoding="utf-8")
    res = _run(torigraph_exe, *args, "--run-python", str(script))
    assert res.returncode == 2
    assert args[-1].split("=")[-1] in res.stderr and "ran" not in res.stdout


def test_valid_option_values_and_missing_file(torigraph_exe: Path, tmp_path: Path) -> None:
    script = tmp_path / "s.py"
    script.write_text("import sys; print('ran', sys.argv[1:])\n", encoding="utf-8")
    # what follows the script belongs to the script
    res = _run(torigraph_exe, "--lang=en_US", "--ui-style=ribbon", "--run-python", str(script), "--lang=fr")
    assert res.returncode == 0 and "ran ['--lang=fr']" in res.stdout
    res = _run(torigraph_exe, str(tmp_path / "無い file.sciprj"), "--run-python", str(script))
    # a file that cannot be opened ends the start; the script must not run on an empty project
    assert res.returncode == 2 and "無い file.sciprj" in res.stderr and "ran" not in res.stdout


def test_help_lists_the_existing_languages(torigraph_exe: Path) -> None:
    out = _run(torigraph_exe, "--help").stdout
    assert "'ja', 'en'" in out and "'fr'" not in out


@pytest.mark.parametrize("method", ["linear", "cubic", "akima"])
def test_integration_limits_between_the_data_points(tg_app: tg.Session, method: str) -> None:
    x = [float(i) for i in range(11)]
    t = tg_app.create_table({"x": x, "y": [2.0] * 11})
    g = tg_app.plot_xy(t, "x", ["y"])
    area = lambda lo, hi, **kw: tg_app.integrate_curve(  # noqa: E731
        g, 0, x_min=lo, x_max=hi, method=method, **kw
    )["area"]
    assert area(1, 9) == pytest.approx(16.0)
    assert area(0.5, 9.5) == pytest.approx(18.0)
    assert area(-5, 20) == pytest.approx(20.0)  # not beyond the data
    # The drawn integral reaches the limits as well.
    assert area(0.5, 9.5, plot_curve=True) == pytest.approx(18.0)
    drawn = tg_app.call("graph.get_info", graph=g.name)["layers"][0]["curves"][-1]
    assert (drawn["x_min"], drawn["x_max"]) == pytest.approx((0.5, 9.5))


def test_curve_eval_says_why_there_is_no_result(tg_app: tg.Session) -> None:
    t1 = tg_app.create_table({"x": [0, 1, 2, 3], "y": [1, 2, 3, 4]})
    t2 = tg_app.create_table({"x": [20, 21, 22, 23], "y": [1, 2, 3, 4]})
    g = tg_app.plot_xy(t1, "x", ["y"])
    g.add_curve(t2, "y", "x")
    r = tg_app.curve_eval(g, 0, 1, op="-")
    assert r["ok"] is False
    # (the message is in the language of the interface)
    assert "20" in r["error"] and "23" in r["error"]


def test_analysis_graphs_look_the_same_after_reopening(tg_app: tg.Session, tmp_path) -> None:
    from PIL import Image, ImageChops

    a = [9.1, 12.4, 10.7, 8.2, 11.5, 13.0, 9.9, 10.1]
    b = [9.9, 12.1, 11.6, 8.8, 11.4, 13.9, 10.1, 10.9]
    c = [3.0, 1.2, 2.2, 4.1, 0.7, 2.9, 1.1, 3.3]
    t = tg_app.create_table({"a": a, "b": b, "c": c})
    names = [
        tg_app.bland_altman(t, "a", "b")["graph"],
        tg_app.call("stats.clustering", table=t.name, k=2)["graph"],
    ]

    def shots(tag: str) -> list:
        out = []
        for i, name in enumerate(names):
            p = tmp_path / f"{tag}{i}.png"
            tg_app.call("graph.export", graph=name, path=str(p), dpi=100)
            out.append(Image.open(p).convert("L"))
        return out

    before = shots("before")
    prj = str(tmp_path / "reopen.sciprj")
    tg_app.save_project(prj)
    tg_app.open_project(prj)
    for name, old, new in zip(names, before, shots("after")):
        assert old.size == new.size
        changed = sum(ImageChops.difference(old, new).histogram()[60:])
        # The points of a scatter curve were joined by a line until the project was reopened.
        assert changed < 40, f"{name}: {changed} pixels differ after reopening"


def test_default_arrhenius_graph_is_readable(tg_app: tg.Session, tmp_path: Path) -> None:
    from PIL import Image

    temps = [300, 350, 400, 450, 500]
    t = tg_app.create_table(
        {"T": temps, "k": [1e13 * math.exp(-80000 / (8.314 * v)) for v in temps]}
    )
    name = tg_app.arrhenius(t, temp_col="T", rate_col="k")["graph"]
    # The data (ln k from -2 to 11) fill the graph, and the legend fits into it.
    lo, hi = _axis(tg_app, name, "y")
    assert hi - lo < 30
    codes = [d["code"] for d in tg_app.graph(name).inspect()["warnings"]]
    assert "LEGEND_CLIPPED" not in codes
    p = tmp_path / "arrhenius.png"
    tg_app.call("graph.export", graph=name, path=str(p), dpi=150)
    img = Image.open(p).convert("L")
    w, h = img.size
    px = img.load()
    lines = [x for x in range(w // 2) if sum(px[x, y] < 90 for y in range(h)) > 0.42 * h]
    # Two frames side by side: the temperatures were not above their 1000/T.
    assert lines and lines[-1] - lines[0] <= 3, lines


def test_arrhenius_result_box_does_not_cover_the_data(tg_app: tg.Session) -> None:
    """A clear place exists above the points; a style preset must not move the box onto them."""
    name = tg_app.load_sample_dataset("arrhenius_diffusion", auto_plot=False)["table"]
    cols = [c["name"] for c in tg_app.table(name).info()["columns"]]
    g = tg_app.graph(
        tg_app.arrhenius(table=name, temp_col=cols[0], rate_col=cols[1], celsius=False)["graph"]
    )
    for restyle in (lambda: None, g.isij_style, g.lab_slide_style):
        restyle()
        lo, hi = _axis(tg_app, g.name, "y")
        assert hi - lo < 12  # the data need 3.2
        codes = [w["code"] for w in g.inspect()["warnings"]]
        assert "CALLOUT_OVERLAPS_DATA" not in codes


# --------------------------------------------------------------------------- legend of bar graphs


NAMES = ["Alpha", "Beta phase", "Gamma", "Delta", "Epsilon", "Zeta"]


def _bar_table(app: tg.Session, series: int, text: bool) -> tg.TableProxy:
    cols: Dict[str, Any] = {"x": ["Al", "Zn", "Mg", "Cu"] if text else [1, 2, 3, 4]}
    for k in range(series):
        cols[NAMES[k]] = [3 + k, 5 - k * 0.5, 4 + (k % 3), 2 + k * 0.7]
    return app.create_table(cols)


@pytest.mark.parametrize("horizontal", [False, True])
@pytest.mark.parametrize("series", [2, 3, 6])
def test_percent_bars_have_an_axis_to_100_percent(
    tg_app: tg.Session, series: int, horizontal: bool
) -> None:
    t = _bar_table(tg_app, series, text=series != 3)
    value = "x" if horizontal else "y"
    g = tg_app.plot_stacked_bars(t, "x", NAMES[:series], horizontal=horizontal, percent_100=True)
    for restyle in (lambda: None, g.isij_style, g.lab_slide_style):
        restyle()
        assert _axis(tg_app, g.name, value) == (0.0, 100.0)
        codes = [w["code"] for w in g.diagnose_layout()]
        assert "LEGEND_OVERLAPS_DATA" not in codes and "LEGEND_CLIPPED" not in codes, codes


@pytest.mark.parametrize("percent", [False, True])
def test_stacked_bars_without_a_legend(tg_app: tg.Session, percent: bool) -> None:
    t = _bar_table(tg_app, 3, text=True)
    g = tg_app.plot_stacked_bars(t, "x", NAMES[:3], percent_100=percent, legend=False)
    assert not g.info()["layers"][0]["legend_visible"]
    lo, hi = _axis(tg_app, g.name, "y")
    assert lo == 0.0
    assert hi == 100.0 if percent else hi <= 1.45 * 14


@pytest.mark.parametrize("horizontal", [False, True])
@pytest.mark.parametrize("series", [2, 4, 6])
def test_stacked_bars_fill_the_graph(tg_app: tg.Session, series: int, horizontal: bool) -> None:
    t = _bar_table(tg_app, series, text=True)
    top = max(sum(c) for c in zip(*[t.get_column(n) for n in NAMES[:series]]))
    g = tg_app.plot_stacked_bars(t, "x", NAMES[:series], horizontal=horizontal)
    for restyle in (lambda: None, g.isij_style):
        restyle()
        assert _axis(tg_app, g.name, "x" if horizontal else "y")[1] <= 1.7 * top
        codes = [w["code"] for w in g.diagnose_layout()]
        assert "LEGEND_OVERLAPS_DATA" not in codes, codes


# --------------------------------------------------------------------------- result boxes


@pytest.fixture(scope="module")
def app_85mm(torigraph_exe: Path, tmp_path_factory: pytest.TempPathFactory) -> Any:
    """New graphs take the page of the last one: 85 mm wide, with the large fonts of the screen."""
    ini = tmp_path_factory.mktemp("page85") / "settings.ini"
    page = {
        "HasSettings": "true",
        "PageUnit": 1,
        "PageWidth": 85,
        "PageHeight": 85,
        "PageDpi": 600,
        "PageZoom": 1.6,
    }
    lines = [f"LastGraphSettings\\{key}={value}" for key, value in page.items()]
    ini.write_text("\n".join(["[2DPlots]", *lines, ""]), encoding="utf-8")
    with pytest.MonkeyPatch.context() as mp:
        mp.setenv("TORIGRAPH_SETTINGS_INI", str(ini))
        with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
            yield app


def _result_graph(app: tg.Session, kind: str) -> str:
    if kind.startswith("tauc"):
        if kind == "tauc":
            ev = [2.5 + i * 0.02 for i in range(76)]
            y = [1e4 * math.sqrt(max(e - 3.2, 0.0)) / e + 1 for e in ev]
            t = app.create_table({"nm": [1239.84 / e for e in ev], "a": y})
            return app.tauc(t, "nm", "a")["graph"]
        ev = [2.5 + i * 0.02 for i in range(76)]
        t = app.create_table({"E": ev, "a": [1e3 * max(e - 3.0, 0) ** 2 / e + 1 for e in ev]})
        return app.tauc(t, "E", "a", direct=False, x_is_wavelength_nm=False)["graph"]
    if kind == "williamson_hall":
        peaks = [(38.5, 100, 0.25), (44.7, 47, 0.28), (65.1, 22, 0.36), (78.2, 24, 0.42)]
        x = [30 + i * 0.05 for i in range(1201)]
        y = [2 + sum(h / (1 + 4 * ((v - c) / w) ** 2) for c, h, w in peaks) for v in x]
        g = app.plot_xy(app.create_table({"x": x, "y": y}), "x", ["y"])
        return app.analyze_xrd(g, 0)["wh_graph"]
    if kind == "nyquist":
        f = [10 ** (5 - i * 0.12) for i in range(56)]
        z = [20 + 1 / (1 / 150 + (2j * math.pi * v) ** 0.9 * 2e-5) for v in f]
        t = app.create_table({"f": f, "re": [a.real for a in z], "im": [a.imag for a in z]})
        return app.eis_fit(t, "f", "re", "im")["nyquist_graph"]
    e = [i * 0.0005 for i in range(300)]
    s = [min(70000 * v, 280 + 250 * (1 - math.exp(-max(v - 0.004, 0) / 0.05))) for v in e]
    s = [a if v < 0.14 else a - 6000 * (v - 0.14) for a, v in zip(s, e)]
    g = app.plot_xy(app.create_table({"e": e, "s": s}), "e", ["s"])
    if kind == "tensile":
        g.analyze_tensile()
        return g.name
    return app.analyze_work_hardening(graph=g, plot_mode=kind)["graph"]


@pytest.mark.parametrize(
    "kind",
    ["tauc", "tauc_indirect", "williamson_hall", "nyquist", "considere", "kocks_mecking", "tensile"],
)
def test_result_box_and_legend_are_clear_of_the_data(app_85mm: tg.Session, kind: str) -> None:
    g = app_85mm.graph(_result_graph(app_85mm, kind))
    for restyle in (lambda: None, g.isij_style):
        restyle()
        codes = [d["code"] for d in g.diagnose_layout()]
        assert not [c for c in codes if c.startswith(("CALLOUT", "LEGEND"))]


@pytest.mark.parametrize("style", ["surface", "scatter", "ribbon"])
def test_3d_range_set_by_the_user_stays(tg_app: tg.Session, tmp_path: Path, style: str) -> None:
    def ranges(g: tg.GraphProxy) -> list:
        info = tg_app.call("graph.get_info", graph=g.name)
        return [info[k] for k in ("x_min", "x_max", "z_min", "z_max")]

    g = _plot3d(tg_app, style)
    if style == "surface":
        m = tg_app.create_matrix(data=[[1.0, 2.0], [3.0, 9.0]], x_min=0.0, x_max=4.0, y_min=0.0, y_max=4.0)
        g = tg_app.plot_3d_matrix(m, style=style)
        edit = lambda v: tg_app.call("matrix.set_data", matrix=m.name, data=[[1.0, 2.0], [3.0, v]])  # noqa: E731
    else:
        t = tg_app.create_table({"x": [0.0, 2.0, 4.0], "y": [0.0, 2.0, 4.0], "z": [1.0, 2.0, 9.0]})
        g = tg_app.plot_3d_xyz(t, 0, 0 if style == "ribbon" else 1, 2, style=style)
        edit = lambda v: t.set_cell(2, 2, v)  # noqa: E731

    g.set_3d_options(z_range=[0.0, 20.0])
    edit(12.0)
    assert ranges(g) == [0.0, 4.0, 0.0, 20.0]
    g.set_3d_options(style="bars")
    g.set_3d_options(x_range=[0.0, 4.0])  # the range it has: now it is a fixed one
    edit(13.0)
    assert ranges(g) == [0.0, 4.0, 0.0, 20.0]
    g.set_3d_options(z_range="auto")  # bars start at 0
    assert ranges(g) == [0.0, 4.0, 0.0, 13.0]
    edit(8.0)
    assert ranges(g) == [0.0, 4.0, 0.0, 8.0]
    with pytest.raises(tg.RpcError):
        g.set_3d_options(z_range="automatic")
    f = tg_app.plot_3d_function("x+y", 0.0, 1.0, 0.0, 1.0)
    with pytest.raises(tg.RpcError):  # nothing to take the range from
        f.set_3d_options(z_range="auto")


def test_3d_bars_look_the_same_whatever_was_drawn_before(app_3d: tg.Session, tmp_path: Path) -> None:
    g = _plot3d(app_3d, "surface")
    _export3d(g, tmp_path)
    g.set_3d_options(style="bars")
    assert _differing(_export3d(g, tmp_path), _export3d(_plot3d(app_3d, "m_bars"), tmp_path)) < 50


# --------------------------------------------------------------------------- labels of objects


def _noise(n: int, sd: float, seed: int = 5) -> List[float]:
    rnd = random.Random(seed)
    return [rnd.gauss(0, sd) for _ in range(n)]


def _bland_altman(app: tg.Session) -> tg.GraphProxy:
    a = [100 + v for v in _noise(40, 15)]
    b = [v + 2 + e for v, e in zip(a, _noise(40, 4, 6))]
    return app.graph(app.bland_altman({"A": a, "B": b}, 0, 1)["graph"])


def _pca(app: tg.Session) -> tg.GraphProxy:
    p, q = _noise(60, 1), _noise(60, 1, 6)
    data = {
        "a": p,
        "b": [0.8 * v + e for v, e in zip(p, _noise(60, 0.3, 7))],
        "c": q,
        "d": [e - v for v, e in zip(q, _noise(60, 0.5, 8))],
    }
    return app.graph(app.pca(data)["graph"])


HKL = {"(111)": 38.5, "(200)": 44.7, "(220)": 65.1, "(311)": 78.2, "(222)": 82.4}


def _xrd(app: tg.Session) -> tg.GraphProxy:
    x = [20 + 0.02 * i for i in range(3500)]
    peaks = list(zip(HKL.values(), (3000, 1500, 900, 1000, 300)))
    y = [50 + sum(h * math.exp(-44.4 * (v - c) ** 2) for c, h in peaks) for v in x]
    g = app.plot_xy({"2theta": x, "I": y}, 0, 1)
    app.analyze_xrd(g, 0, create_wh_plot=False)
    return g


@pytest.fixture()
def factory_app(torigraph_exe: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> Any:
    """A new user: no graph before this one has set the page and the fonts of new graphs."""
    monkeypatch.setenv("TORIGRAPH_SETTINGS_INI", str(tmp_path / "factory.ini"))
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        yield app


def _named_points(kind: str, layer: Dict[str, Any]) -> List[Tuple[Dict[str, Any], float, float]]:
    """Every label with the pixel position of the line, arrow head or peak it names."""
    x0, y0, w, h = layer["canvas_rect_px"]
    ax, ay = layer["axes"]["x"], layer["axes"]["y"]

    def px(x: float, y: float) -> Tuple[float, float]:
        return (
            x0 + w * (x - ax["min"]) / (ax["max"] - ax["min"]),
            y0 + h * (ay["max"] - y) / (ay["max"] - ay["min"]),
        )

    labels = layer["text_markers"]
    if kind == "bland_altman":
        out = [(m, *px(ax["max"], float(m["text"].split("=")[1]))) for m in labels]
        assert len(out) == 3
    elif kind == "pca":
        tips = [a for a in layer["arrows"] if a["end_arrow"]]
        assert [m["text"] for m in labels] == list("abcd") and len(tips) == 4
        out = [(m, *px(a["x2"], a["y2"])) for m, a in zip(labels, tips)]
    else:
        assert {m["text"] for m in labels} == set(HKL)
        tops = dict(zip(HKL, (3050, 1550, 950, 1050, 350)))
        out = [(m, *px(HKL[m["text"]], tops[m["text"]])) for m in labels]
    return out


@pytest.mark.parametrize("page", ["factory", "85mm"])
@pytest.mark.parametrize("kind", ["bland_altman", "pca", "xrd"])
def test_labels_stay_beside_the_object_they_name(
    request: pytest.FixtureRequest, tmp_path: Path, kind: str, page: str
) -> None:
    """R5-figures-1, -10: labels of lines, arrows and peaks went elsewhere and changed colour."""
    app = request.getfixturevalue("factory_app" if page == "factory" else "app_85mm")
    g = {"bland_altman": _bland_altman, "pca": _pca, "xrd": _xrd}[kind](app)
    colors = [m["color"] for m in g.inspect()["layers"][0]["text_markers"]]

    def check(when: str) -> None:
        layer = g.inspect()["layers"][0]
        points = _named_points(kind, layer)
        x0, y0, w, h = layer["canvas_rect_px"]
        boxes = []
        for m, x, y in points:
            left, top, bw, bh = m["bbox_px"]
            cx, cy = left + bw / 2, top + bh / 2
            boxes.append((left + 0.42 * bw, top + 0.3 * bh, left + 0.58 * bw, top + 0.7 * bh))
            where = f"{when}: {m['text']} at {m['bbox_px']}, object at {x:.0f}, {y:.0f}"
            # the box has a blank margin on every side
            assert x0 - 0.35 * bh <= left and left + bw <= x0 + w + 0.8 * bh, where
            assert y0 - 0.35 * bh <= top and top + bh <= y0 + h + 0.35 * bh, where
            if kind == "bland_altman":
                assert 0.2 * bh < abs(cy - y) < 1.1 * bh, where
                assert abs(cy - y) <= min(abs(cy - p[2]) for p in points), where
            else:
                reach = math.hypot(bw / 2, bh / 2) + 1.2 * bh
                own = math.hypot(cx - x, cy - y)
                assert own <= reach, where
                assert own <= min(math.hypot(cx - p[1], cy - p[2]) for p in points) + 1, where
            if kind == "xrd":
                assert cy < y and abs(cx - x) < 0.75 * bw, where
        for i, a in enumerate(boxes):
            for b in boxes[:i]:
                assert a[0] >= b[2] or b[0] >= a[2] or a[1] >= b[3] or b[1] >= a[3], (when, a, b)
        # drawn there, too: a box alone says nothing about the picture
        page = g.inspect()["page"]
        picture = tmp_path / "labels.png"
        g.export(picture, dpi=150)
        with Image.open(picture) as im:
            grey = im.convert("L")
        px, py, pw, ph = 0, 0, page["width_px"], page["height_px"]
        if page["unit"] == "px":  # such a page is cut to its layers
            rects = [la["layer_rect_px"] for la in g.inspect()["layers"]]
            px, py = min(q[0] for q in rects), min(q[1] for q in rects)
            pw, ph = max(q[0] + q[2] for q in rects) - px, max(q[1] + q[3] for q in rects) - py
        fx, fy = grey.width / pw, grey.height / ph
        for m, _x, _y in points:
            left, top, bw, bh = m["bbox_px"]
            # the middle of the box, without the line or peak beside it
            x1, x2 = left - px + 0.2 * bw, left - px + 0.8 * bw
            # the margins of the box grow with the page zoom, those of the picture do not
            y1, y2 = top - py + 0.3 * bh, top - py + (1.0 if kind == "xrd" else 0.7) * bh
            box = grey.crop((int(x1 * fx), int(y1 * fy), int(x2 * fx), int(y2 * fy)))
            ink = sum(box.histogram()[:200]) / (box.width * box.height)
            assert ink > 0.05, f"{when}: {m['text']} is not drawn ({ink:.3f})"
        marks = layer["text_markers"]
        assert len({m["font_size"] for m in marks}) == 1, when
        if kind != "xrd":
            assert [m["color"] for m in marks] == colors, when

    check("new")
    g.auto_layout()
    check("auto_layout")
    for preset in ("isij_85mm", "lab_slide_83mm", "journal_2col_175mm"):
        g.apply_style_preset(preset)
        check(preset)
        g.auto_layout()
        check(preset + " + auto_layout")
    app.call("graph.set_page_size", graph=g.name, width=120, height=90, unit="mm")
    check("page size")
    path = tmp_path / "labels.sciprj"
    name = g.name
    app.save_project(str(path))
    app.open_project(str(path), force=True)
    g = app.graph(name)
    check("reopened")
    g.apply_style_preset("isij_85mm")
    check("preset after reopening")


@pytest.mark.parametrize("language", ["en", "ja"])
@pytest.mark.parametrize("page", ["factory", "85mm"])
def test_paired_plot_text_is_in_the_frame(
    request: pytest.FixtureRequest, page: str, language: str
) -> None:
    """R5-figures-3: the text ran over the title and the bracket through the legend."""
    a = [100 + v for v in _noise(12, 15)]
    b = [v + 12 + e for v, e in zip(a, _noise(12, 6, 6))]
    app = request.getfixturevalue("factory_app" if page == "factory" else "app_85mm")
    app.set_language(language)
    try:
        g = app.graph(app.paired_plot({"Before": a, "After": b}, 0, 1)["graph"])
        for step in ("new", "auto", "isij_85mm", "auto", "lab_slide_83mm", "auto"):
            if step == "auto":
                g.auto_layout()
            elif step != "new":
                g.apply_style_preset(step)
            layer = g.inspect()["layers"][0]
            x0, y0, w, h = layer["canvas_rect_px"]
            (text,) = layer["text_markers"]
            left, top, bw, bh = text["bbox_px"]
            assert x0 - 0.35 * bh <= left and left + bw <= x0 + w + 0.8 * bh, step
            assert y0 - 0.35 * bh <= top, step
            legend = layer["legend"]["bbox_px"]
            bar = top + bh  # the bracket is just below the text
            assert legend[1] >= bar or legend[1] + legend[3] <= top + 0.3 * bh, (step, text, legend)
    finally:
        app.set_language("ja" if page == "85mm" else "en")


def _roc(app: tg.Session) -> Dict[str, Any]:
    y = [i % 2 for i in range(80)]
    return app.roc({"y": y, "m": [v + e for v, e in zip(y, _noise(80, 0.8))]}, 0, [1])


def _survival(app: tg.Session) -> Dict[str, Any]:
    rnd = random.Random(3)
    data = {
        "t": [rnd.expovariate(0.05) for _ in range(40)],
        "e": [int(rnd.random() < 0.7) for _ in range(40)],
        "g": [i % 2 for i in range(40)],
    }
    return app.kaplan_meier(data, 0, 1, group_col=2)


@pytest.mark.parametrize("language", ["en", "ja"])
@pytest.mark.parametrize("make", [_roc, _survival])
def test_result_text_is_not_cut_off(factory_app: tg.Session, make: Any, language: str) -> None:
    """R5-figures-8: the cut-off value in Japanese ran out of the frame."""
    factory_app.set_language(language)
    g = factory_app.graph(make(factory_app)["graph"])
    for preset in (None, "isij_85mm", "lab_slide_83mm"):
        if preset:
            g.apply_style_preset(preset)
        info = g.inspect()
        codes = [w["code"] for w in info["warnings"]]
        assert not [c for c in codes if c.startswith(("CALLOUT", "LEGEND"))], preset
        x0, _, w, _ = info["layers"][0]["canvas_rect_px"]
        left, _, bw, _ = info["layers"][0]["text_markers"][0]["bbox_px"]
        assert x0 <= left and left + bw <= x0 + w + 8, preset


@pytest.mark.parametrize("plot", ["plot_box", "plot_violin", "plot_histogram"])
def test_every_sample_of_inline_data_is_plotted(tg_app: tg.Session, plot: str) -> None:
    """R5-figures-6: the first group is the X column of the new table and was left out."""
    data = {"Control": _noise(30, 1), "Drug A": _noise(30, 2), "Drug B": _noise(30, 3)}
    draw = getattr(tg_app, plot)
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        curves = draw(data).inspect()["layers"][0]["curves"]
        named = draw(tg_app.create_table(data), cols=[0, 1, 2]).inspect()["layers"][0]["curves"]
    assert len(curves) == len(named) >= 3
    # a table with an X column keeps it out, and says so
    table = tg_app.create_table(data)
    with pytest.warns(UserWarning, match="Control"):
        g = draw(table)
    assert len(g.inspect()["layers"][0]["curves"]) < len(named)
    assert table.info()["columns"][0]["plot_designation"] == "X"


@pytest.mark.parametrize("distribution", ["lognormal", "gumbel"])
def test_probability_plot_box_makes_way_after_a_preset(tg_app: tg.Session, distribution: str) -> None:
    """R5-figures-7: a preset left the result box on the points and the fit line."""
    for seed in range(3):
        v = [math.exp(3 + 0.4 * e) for e in _noise(30, 1, seed)]
        g = tg_app.graph(tg_app.probability_plot({"v": v}, 0, distribution=distribution)["graph"])
        g.apply_style_preset("isij_85mm")
        codes = [w["code"] for w in g.inspect()["warnings"]]
        assert not [c for c in codes if c.startswith("CALLOUT")], (seed, codes)


def test_sample_graphs_have_a_free_legend(factory_app: tg.Session) -> None:
    """R5 lead-4: the legends of two samples covered their curves as delivered."""
    for sample in ("nanoindentation_load_depth", "cyclic_hysteresis_bauschinger"):
        name = factory_app.load_sample_dataset(sample)["graph"]
        codes = [w["code"] for w in factory_app.graph(name).inspect()["warnings"]]
        assert "LEGEND_OVERLAPS_DATA" not in codes, sample


def test_pareto_shows_the_percent_scale(tg_app: tg.Session) -> None:
    """R5-figures-13: the right axis had a title and ticks but no numbers."""
    g = tg_app.plot_pareto({"c": ["Pore", "Scratch", "Crack"], "n": [45, 30, 12]}, 0, 1)
    code = [c for c in g.to_python()["code"].splitlines() if c.startswith("g.set_axis('right'")]
    assert len(code) == 1 and "show_labels=True" in code[0]


def test_pole_figure_maxima_keep_their_colour_on_a_small_page(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """R5-figures-11: at 85 mm the contour lines merged and the maxima were black."""
    image = pytest.importorskip("PIL.Image")
    data: Dict[str, List[float]] = {"a": [], "b": [], "I": []}
    for a in range(0, 91, 5):
        for b in range(0, 360, 5):
            data["a"].append(a)
            data["b"].append(b)
            peak = math.cos(math.radians(4 * b)) > 0.7
            data["I"].append(1 + 5 * math.exp(-(((a - 55) / 8) ** 2)) * peak)
    g = tg_app.plot_pole_figure(data, 0, 1, 2)
    shares = []
    for preset in (None, "isij_85mm"):
        if preset:
            g.apply_style_preset(preset)
        path = tmp_path / "pole.png"
        g.export(str(path), dpi=600)
        info = g.inspect()
        with image.open(path) as im:
            zoom = im.width / info["page"]["width_px"]
            x, y, w, h = (v * zoom for v in info["layers"][0]["canvas_rect_px"])
            shot = im.convert("RGB").crop((int(x), int(y), int(x + w), int(y + h)))
        colours = shot.getcolors(shot.width * shot.height)
        low = sum(n for n, (r, gr, b) in colours if gr < 15 and b > 70)  # most of the circle
        high = sum(n for n, (r, gr, b) in colours if gr > 150 and b < 140)
        shares.append(high / low)
    assert shares[1] > 0.5 * shares[0], shares


@pytest.mark.parametrize("kind", ["tauc", "weibull", "arrhenius"])
def test_preset_makes_only_the_room_the_result_box_needs(tg_app: tg.Session, kind: str) -> None:
    """R5 lead-3: the Y range became up to 3.9 times as long, with the data at the bottom."""
    if kind == "tauc":
        g = tg_app.graph(_result_graph(tg_app, "tauc"))
    elif kind == "weibull":
        s = [500 * (-math.log(1 - (i + 0.5) / 30)) ** (1 / 12) for i in range(30)]
        g = tg_app.graph(tg_app.weibull({"s": s}, 0)["graph"])
    else:
        t = [300.0, 350, 400, 450, 500, 550, 600]
        k = [1e3 * math.exp(-50000 / 8.314 / v) for v in t]
        g = tg_app.graph(tg_app.arrhenius({"T": t, "k": k}, 0, 1, celsius=False)["graph"])
    lo, hi = _axis(tg_app, g.name, "y")
    for preset in ("isij_85mm", "lab_slide_83mm"):
        g.apply_style_preset(preset)
        g.auto_layout()
        new_lo, new_hi = _axis(tg_app, g.name, "y")
        assert (new_hi - new_lo) / (hi - lo) < 2.5, preset
        codes = [w["code"] for w in g.inspect()["warnings"]]
        assert not [c for c in codes if c.startswith(("CALLOUT", "LEGEND"))], (preset, codes)


def test_axis_limits_of_a_plot_call_are_not_reported_as_ignored(tg_app: tg.Session) -> None:
    """The limits were applied, but a warning said "'xlim' was ignored" for every plot but plot.xy."""
    t = tg_app.create_table({"a": [1.0, 2.0, 2.0, 3.0, 5.0], "b": [2.0, 4.0, 5.0, 4.0, 1.0]})
    limits = {"xlim": [0.5, 7.5], "ylim": [-2.0, 9.0]}
    for g in (
        tg_app.plot_histogram(t, "a", bins=4, **limits),
        tg_app.plot_box(t, ["a", "b"], **limits),
        tg_app.plot_violin(t, ["a", "b"], **limits),
        tg_app.plot_qq(t, "a", **limits),
        tg_app.plot_waterfall(t, "a", ["b"], **limits),
    ):
        assert [list(_axis(tg_app, g.name, axis)) for axis in "xy"] == list(limits.values()), g.name


# --------------------------------------------------------------------------- everything is drawn

MAGENTA = "#ff00ff"


def _pictures(g: tg.GraphProxy, tmp_path: Path) -> Dict[str, Any]:
    """The graph as exported to PNG, SVG and PDF, all 700 pixels wide."""
    fitz = pytest.importorskip("pymupdf", reason="PyMuPDF is needed to draw the SVG and PDF files")
    out = {}
    for kind in ("png", "svg", "pdf"):
        path = tmp_path / f"drawn.{kind}"
        g.export(path, dpi=200)
        with fitz.open(path) as doc:
            zoom = 700 / doc[0].rect.width
            pix = doc[0].get_pixmap(matrix=fitz.Matrix(zoom, zoom), alpha=False)
            out[kind] = Image.frombytes("RGB", (pix.width, pix.height), pix.samples)
    return out


def _magenta(im: Any) -> Any:
    """255 where the picture is magenta, also when blended with white at the edges."""
    r, gr, b = im.split()
    low = ImageChops.darker(r, b)
    return ImageChops.subtract(low, gr).point(lambda v: 255 if v > 90 else 0)


def _with_image(g: tg.GraphProxy, tmp_path: Path) -> tg.GraphProxy:
    picture, project = tmp_path / "in.png", tmp_path / "in.sciprj"
    Image.new("RGB", (8, 8), MAGENTA).save(picture)
    g.session.save_project(project)
    text = project.read_text(encoding="utf-8")
    line = f"<image>\t{picture}\t2\t8\t4\t6</image>\n"
    assert text.count("</graph>") == 1
    project.write_text(text.replace("</graph>", line + "</graph>"), encoding="utf-8")
    g.session.open_project(project)
    return g.session.graph(g.name)


# What is added to a line along y = 1, and the fewest magenta pixels it must bring into a picture
# 700 pixels wide: about half of what it has now.
DRAWN: Dict[str, Tuple[Any, int]] = {
    "curve": (lambda g, t, p: g.add_curve(t, 2, x_col=0, style="line", color=MAGENTA, lw=2), 750),
    "symbols": (lambda g, t, p: g.add_curve(t, 2, x_col=0, style="scatter", color=MAGENTA, ms=9), 500),
    "error bars": (lambda g, t, p: g.add_error_bars(3, curve=0, color=MAGENTA), 500),
    "legend": (
        lambda g, t, p: g.set_legend(visible=True, text=f"<span style='color:{MAGENTA}'>Legend</span>"),
        280,
    ),
    "text": (lambda g, t, p: g.add_text("Yield point", 3, 7, font_size=16, color=MAGENTA), 300),
    "turned text": (
        lambda g, t, p: g.add_text("Yield point", 3, 7, font_size=16, color=MAGENTA, angle=30),
        300,
    ),
    "arrow": (lambda g, t, p: g.add_arrow(2, 3, 8, 8, color=MAGENTA, width=2), 500),
    "band": (
        lambda g, t, p: g.add_shaded_band([2, 8], [4, 4], [8, 8], color=MAGENTA, alpha=255),
        36000,
    ),
    "reference line": (lambda g, t, p: g.add_reference_line(5, color=MAGENTA, width=2), 450),
    "label of a line": (
        lambda g, t, p: g.add_reference_line(5, label="Proof stress", color=MAGENTA, width=0.5),
        1250,  # the line alone has 930
    ),
    "image": (lambda g, t, p: _with_image(g, p), 6000),
}


@pytest.mark.parametrize("item", DRAWN)
def test_every_item_is_in_the_exported_pictures(tg_app: tg.Session, tmp_path: Path, item: str) -> None:
    """R6-diffgraph-1: labels had the right box in graph.inspect and were not drawn at all."""
    tg_app.new_project(force=True)
    x = list(range(1, 10))
    t = tg_app.create_table({"x": x, "y": [1.0] * 9, "y2": [float(v) for v in x], "e": [0.6] * 9})
    g = tg_app.plot_xy(t, 0, 1, style="line")
    g.set_axis("x", min=0, max=10)
    g.set_axis("y", min=0, max=10)
    g.set_legend(visible=False)
    before = _pictures(g, tmp_path)
    add, least = DRAWN[item]
    changed = add(g, t, tmp_path)
    after = _pictures(changed if isinstance(changed, tg.GraphProxy) else g, tmp_path)
    for kind in before:
        assert _count(_magenta(before[kind])) == 0, kind
        mask = _magenta(after[kind])
        assert _count(mask) >= least, (kind, _count(mask))
        left, top, right, bottom = mask.getbbox()
        if item in ("text", "turned text"):
            assert (bottom - top > 0.45 * (right - left)) == (item == "turned text"), kind
    tg_app.new_project(force=True)


def test_labels_of_the_results_are_in_the_exported_pictures(tg_app: tg.Session, tmp_path: Path) -> None:
    g = _bland_altman(tg_app)
    seen = _pictures(g, tmp_path)
    canvas = g.inspect()["layers"][0]["canvas_rect_px"]
    for _ in range(3):
        g.remove_marker(kind="text", index=0)
    assert g.inspect()["layers"][0]["canvas_rect_px"] == canvas
    for kind, im in _pictures(g, tmp_path).items():
        assert _differing(seen[kind], im) > 2500, kind


def test_colour_bar_and_axis_break_are_in_the_exported_pictures(tg_app: tg.Session, tmp_path: Path) -> None:
    m = tg_app.create_matrix(data=[[float(r + c) for c in range(12)] for r in range(12)])
    g = tg_app.plot_matrix(m, style="colormap")
    g.apply_style_preset("isij_85mm")  # exported as a whole page
    seen = {}
    for visible in (True, False):
        g.set_colorbar(palette="viridis", visible=visible)
        x, y, w, h = g.inspect()["layers"][0]["canvas_rect_px"]
        page = g.inspect()["page"]["width_px"]
        for kind, im in _pictures(g, tmp_path).items():
            zoom = im.width / page
            right = int((x + w) * zoom)
            bar = im.crop((right + 8, int(y * zoom), right + 28, int((y + h) * zoom)))
            # not by colour: MuPDF draws the gradient of the SVG file black
            seen[kind, visible] = _count(bar.convert("L").point(lambda v: 255 if v < 230 else 0))
    for kind in ("png", "svg", "pdf"):
        assert seen[kind, True] > 6000 and seen[kind, False] < 500, seen

    t = tg_app.create_table({"x": [0.0, 100.0], "y": [5.0, 5.0]})
    g = tg_app.plot_xy(t, 0, 1, style="line")
    g.set_curve_style(0, color=MAGENTA, lw=2)
    g.set_axis("x", min=0, max=100)
    whole = _pictures(g, tmp_path)
    g.set_axis_break("x", start=20, end=80)
    for kind, im in _pictures(g, tmp_path).items():
        columns = []
        for picture in (whole[kind], im):
            mask = _magenta(picture)
            left, _, right, _ = mask.getbbox()
            columns.append([mask.crop((c, 0, c + 1, mask.height)).getbbox() is None for c in range(left, right)])
        assert not any(columns[0]) and sum(columns[1]) >= 3, (kind, sum(columns[1]))

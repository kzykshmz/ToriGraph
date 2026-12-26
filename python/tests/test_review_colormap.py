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

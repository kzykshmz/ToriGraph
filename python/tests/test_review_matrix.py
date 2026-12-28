"""Live regressions for matrices and their heat maps (independent review)."""

from __future__ import annotations

from pathlib import Path
from typing import Any, Tuple

import pytest
import torigraph as tg

pytest.importorskip("numpy")
pytest.importorskip("PIL")

import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

YELLOW = (253, 231, 37)  # the highest value of Viridis


def _descending(app: tg.Session, style: str = "colormap") -> Tuple[tg.MatrixProxy, tg.GraphProxy]:
    """x 0..10, y 6..0 (first row at y = 6) with the highest values at x >= 8, y >= 4."""
    app.new_project(force=True)
    z = np.zeros((4, 6))
    z[:2, 4:] = 9
    m = app.create_matrix(4, 6, name="M", x_min=0, x_max=10, y_min=6, y_max=0)
    m.set_data(z.tolist())
    return m, app.plot_matrix(m, style=style, graph_name="G")


def _y(g: tg.GraphProxy) -> Tuple[float, float, bool]:
    a = g.info()["layers"][0]["axes"]["y"]
    return round(a["min"], 6), round(a["max"], 6), a["inverted"]


def _yellow_is_low(g: tg.GraphProxy, path: Path) -> bool:
    g.export(path, dpi=80)
    a = np.asarray(Image.open(path).convert("RGB")).astype(int)
    a = a[:, : int(a.shape[1] * 0.8)]  # without the colour bar
    rows = np.nonzero((abs(a - YELLOW).sum(2) < 60).any(1))[0]
    assert rows.size
    return bool(rows.mean() > a.shape[0] / 2)


# --- R8-matrix-1: the axis of a matrix with descending coordinates keeps its direction -------


@pytest.mark.parametrize("style", ["colormap", "contour", "grayscale"])
def test_descending_matrix_keeps_its_direction_on_reopen(
    tg_app: tg.Session, tmp_path: Path, style: str
) -> None:
    _, g = _descending(tg_app, style)
    assert _y(g) == (0, 6, True)
    tg_app.save_project(tmp_path / "d.sciprj")
    tg_app.open_project(tmp_path / "d.sciprj", force=True)
    assert _y(tg_app.graph("G")) == (0, 6, True)


def test_descending_matrix_keeps_its_direction_after_changes(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    m, g = _descending(tg_app)
    assert _yellow_is_low(g, tmp_path / "a.png")
    m.set_coordinates(0, 10, 12, 0)
    assert _y(g) == (0, 12, True)
    assert _yellow_is_low(g, tmp_path / "b.png")
    tg_app.call("app.undo", matrix=m.name)
    assert _y(g) == (0, 6, True)
    t = tg_app.create_table({"x": [1, 9], "y": [1, 5]}, name="T")
    g.add_curve(t, "y", "x", style="scatter")
    assert _y(g)[2]
    assert _yellow_is_low(g, tmp_path / "c.png")


def test_ascending_matrix_is_not_inverted(tg_app: tg.Session) -> None:
    m, g = _descending(tg_app)
    m.set_coordinates(0, 10, 0, 6)
    g = tg_app.plot_matrix(m, graph_name="G2")
    assert _y(g) == (0, 6, False)

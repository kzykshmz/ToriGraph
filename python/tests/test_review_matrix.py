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


# --- R8-matrix-2: crack along x, void ahead of the tip ----------------------------------------


def test_ct_sample_has_the_crack_along_x(tg_app: tg.Session) -> None:
    tg_app.new_project(force=True)
    res = tg_app.load_sample_dataset("ct_local_strain_map")
    name = next(w["name"] for w in tg_app.list_windows() if w["type"] == "Matrix")
    z = tg_app.matrix(name).to_numpy()
    assert res and z.shape == (128, 128)

    def at(x: float, y: float) -> float:
        return float(z[round(y / 200 * 127), round(x / 200 * 127)])

    assert at(30, 100) < 0  # compressive wake behind the tip (68, 100)
    assert at(75, 100) > 1  # in front of the tip
    # the void at (136, 104): high strain above it, low strain beside it
    assert at(136, 114) > at(146, 104) + 0.5


# --- R8-matrix-3: the inverse 2D FFT is on the axis of the original ---------------------------


@pytest.mark.parametrize("shift", [True, False])
def test_ifft2d_has_real_space_coordinates(tg_app: tg.Session, shift: bool) -> None:
    tg_app.new_project(force=True)
    z = np.arange(24.0).reshape(4, 6) % 7
    m = tg_app.create_matrix(4, 6, name="M", x_min=0, x_max=10, y_min=0, y_max=6)
    m.set_data(z.tolist())
    f = tg_app.matrix(m.fft2d(shift=shift)["name"])
    r = tg_app.matrix(f.fft2d(inverse=True, shift=shift)["name"]).info()
    got = [r[k] for k in ("x_min", "x_max", "y_min", "y_max")]
    assert got == pytest.approx([0, 10, 0, 6])


# --- R8-docsclaims-1: limits of a logarithmic colour scale in data units ----------------------


def _z_range(g: tg.GraphProxy) -> Tuple[Any, Any, Any, Any]:
    layer = g.info()["layers"][0]
    bar, spec = layer["axes"]["right"], layer["spectrograms"][0]
    return bar["min"], bar["max"], spec["z_min"], spec["z_max"]


def test_one_limit_of_a_log_color_scale(tg_app: tg.Session) -> None:
    tg_app.new_project(force=True)
    m = tg_app.create_matrix([[1.0, 5, 10], [50, 100, 200], [300, 500, 1000]])
    g = tg_app.plot_matrix(m)
    g.set_colorbar(log=True)
    assert _z_range(g) == pytest.approx((1, 1000, 1, 1000))
    g.set_colorbar(z_min=2)
    assert _z_range(g) == pytest.approx((2, 1000, 2, 1000))
    g.set_colorbar(z_max=700)
    assert _z_range(g) == pytest.approx((2, 700, 2, 700))
    g.set_colorbar(z_min=10)
    assert _z_range(g) == pytest.approx((10, 700, 10, 700))

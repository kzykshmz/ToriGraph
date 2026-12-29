"""Regression tests for the look, the export and the options of 3D graphs."""

from __future__ import annotations

import math
import re
from pathlib import Path
from typing import Any, Iterator, List, Optional

import pytest

import torigraph as tg

Image = pytest.importorskip("PIL.Image")
ImageChops = pytest.importorskip("PIL.ImageChops")


def _has_graphics_driver() -> bool:
    """False if Windows has only its own display drivers, whose OpenGL is that of 1996."""
    import ctypes
    from ctypes import wintypes

    class Device(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("name", wintypes.WCHAR * 32),
                    ("text", wintypes.WCHAR * 128), ("flags", wintypes.DWORD),
                    ("id", wintypes.WCHAR * 128), ("key", wintypes.WCHAR * 128)]

    dev, i = Device(), 0
    dev.cb = ctypes.sizeof(dev)
    while ctypes.windll.user32.EnumDisplayDevicesW(None, i, ctypes.byref(dev), 0):
        if dev.flags & 1 and not dev.text.startswith("Microsoft"):  # part of the desktop
            return True
        i += 1
    return False


@pytest.fixture(scope="module")
def driver(torigraph_exe: Path, tmp_path_factory: pytest.TempPathFactory) -> Iterator[tg.Session]:
    """ToriGraph with the OpenGL driver of the machine, as users start it."""
    if not _has_graphics_driver():
        pytest.skip("no graphics driver here (virtual machine or remote desktop)")
    with pytest.MonkeyPatch.context() as env:
        env.delenv("QT_OPENGL", raising=False)
        env.delenv("QT_OPENGL_DLL", raising=False)
        with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
            out = tmp_path_factory.mktemp("renderer") / "probe.svg"
            _peak(app).export(str(out))
            if "<image" in out.read_text("utf-8", "replace"):
                pytest.skip("no usable OpenGL driver here")
            yield app


def _peak(app: tg.Session, x: Any = (0.0, 10.0), y: Any = (0.0, 5.0)) -> tg.GraphProxy:
    """A surface with one peak at x = 3, y = 2 of its axes; x and y are (first, last) of the matrix."""
    nx, ny = 11, 8
    lo_x, lo_y = min(x), min(y)
    xs = [x[0] + (x[1] - x[0]) * i / (nx - 1) - lo_x for i in range(nx)]
    ys = [y[0] + (y[1] - y[0]) * i / (ny - 1) - lo_y for i in range(ny)]
    data = [[5 * math.exp(-((a - 3) ** 2 + (b - 2) ** 2) / 4) for a in xs] for b in ys]
    m = app.create_matrix(data=data, x_min=x[0], x_max=x[1], y_min=y[0], y_max=y[1])
    return app.plot_3d_matrix(m, style="surface")


def _export(g: tg.GraphProxy, tmp_path: Path, dpi: int = 96, **kw: Any) -> Any:
    out = tmp_path / "g3.png"
    g.export(str(out), dpi=dpi, **kw)
    im = Image.open(out)
    im.load()
    return im if kw else im.convert("RGB")


def _differing(a: Any, b: Any) -> int:
    assert a.size == b.size
    diff = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0)
    return int(diff.histogram()[255])


def _ink(im: Any, limit: int = 128) -> Any:
    return im.convert("L").point(lambda v: 255 if v < limit else 0)


# -- R9-threed-3 ----------------------------------------------------------------------------------


def test_3d_numbers_of_a_descending_matrix_stand_outside_the_box(
    driver: tg.Session, tmp_path: Path
) -> None:
    """The ticks, numbers and titles pointed into the box, behind the surface."""
    up = _export(_peak(driver, (10.0, 20.0), (100.0, 105.0)), tmp_path)
    for x, y in (
        ((20.0, 10.0), (100.0, 105.0)),
        ((10.0, 20.0), (105.0, 100.0)),
        ((20.0, 10.0), (105.0, 100.0)),
    ):
        g = _peak(driver, x, y)
        info = g.call("graph.get_info")
        assert (info["x_min"], info["x_max"]) == (10.0, 20.0)
        assert (info["y_min"], info["y_max"]) == (100.0, 105.0)
        # The cells are split into triangles from another corner, which moves some edge pixels.
        assert _differing(up, _export(g, tmp_path)) < 400


# -- R9-threed-4 ----------------------------------------------------------------------------------


@pytest.mark.parametrize("rotation", [15, 45])
def test_orthogonal_3d_graph_has_the_size_of_the_perspective_one(
    driver: tg.Session, tmp_path: Path, rotation: int
) -> None:
    """It was 1.4 times larger, and the axis titles outside of the picture were left out."""
    g = _peak(driver)
    g.set_3d_options(z_rotation=rotation, legend=False)

    def size() -> List[int]:
        box = _ink(_export(g, tmp_path)).getbbox()
        return [box[2] - box[0], box[3] - box[1]]

    perspective = size()
    g.set_3d_options(orthogonal=True)
    orthogonal = size()
    for p, o in zip(perspective, orthogonal):
        assert 0.85 * p < o < 1.1 * p, (perspective, orthogonal)
    with_titles = _export(g, tmp_path)
    for i in range(3):  # each axis title is in the picture
        g.set_3d_options(axes_labels=["" if k == i else f"{'XYZ'[k]} axis" for k in range(3)])
        assert _differing(with_titles, _export(g, tmp_path)) > 60, "XYZ"[i]


# -- R9-threed-5 ----------------------------------------------------------------------------------


def test_3d_export_looks_the_same_at_every_resolution(driver: tg.Session, tmp_path: Path) -> None:
    """At 300 dpi the titles stood on the numbers and the lines of the box were hairlines."""
    g = _peak(driver)
    g.set_3d_options(axes_labels=["x / mm", "y / mm", "z / MPa"], legend=True)

    def darkness(im: Any) -> float:
        hist = im.convert("L").histogram()
        return sum((255 - v) * n for v, n in enumerate(hist)) / 255

    # Only the box, the numbers and the titles: no data colours in the picture.
    g.set_3d_options(from_color="#ffffff", to_color="#ffffff", style="filled")
    small = _export(g, tmp_path, 96)
    for dpi in (288, 576):
        large = _export(g, tmp_path, dpi).resize(small.size, Image.BOX)
        assert darkness(large) == pytest.approx(darkness(small), rel=0.15), dpi
        a, b = _ink(small, 200).getbbox(), _ink(large, 200).getbbox()
        assert all(abs(p - q) <= 4 for p, q in zip(a, b)), (dpi, a, b)
    assert _differing(small, _export(g, tmp_path, 96)) == 0  # everything is as before


def test_3d_cross_hairs_keep_their_width_in_the_export(driver: tg.Session, tmp_path: Path) -> None:
    g = _peak(driver)
    g.set_3d_options(style="scatter", coord_style="none", legend=False)
    g.set_3d_options(from_color="#000000", to_color="#000000")
    path = tmp_path / "cross.sciprj"
    driver.save_project(str(path))
    text = re.sub(r"\tpoints\t[^\r\n]*", "\tcross\t0.05\t3\t0\t0", path.read_text("utf-8"))
    assert "\tcross\t" in text
    path.write_text(text, "utf-8")
    driver.open_project(str(path), force=True)
    g = driver.graph(g.name)
    share = []  # of the picture that the crosses cover
    for dpi in (96, 480):
        im = _export(g, tmp_path, dpi)
        share.append(_ink(im).histogram()[255] / (im.width * im.height))
    assert share[0] > 0.005
    assert share[1] == pytest.approx(share[0], rel=0.3)


# -- R9-threed-8 ----------------------------------------------------------------------------------


def test_reverse_colormap_alone_turns_the_map_of_the_graph(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """It was ignored without a word when colormap was not in the same call."""
    g = _peak(tg_app)
    g.set_3d_options(colormap="viridis")
    plain = _export(g, tmp_path)
    g.set_3d_options(colormap="viridis", reverse_colormap=True)
    turned = _export(g, tmp_path)
    assert _differing(plain, turned) > 1000
    g.set_3d_options(colormap="viridis")
    g.set_3d_options(reverse_colormap=True)
    assert _differing(turned, _export(g, tmp_path)) == 0
    g.set_3d_options(x_rotation=30)  # not in the call: stays
    assert _differing(turned, _export(g, tmp_path)) == 0
    g.set_3d_options(reverse_colormap=False)
    assert _differing(plain, _export(g, tmp_path)) == 0

    two = _peak(tg_app)
    two.set_3d_options(reverse_colormap=False)
    with pytest.raises(tg.ToriGraphError, match="reverse_colormap"):
        two.set_3d_options(reverse_colormap=True)
    with pytest.raises(tg.ToriGraphError, match="reverse_colormap"):
        g.set_3d_options(from_color="#ff0000", reverse_colormap=True)


# -- leads ----------------------------------------------------------------------------------------


def _svg_numbers(g: tg.GraphProxy, tmp_path: Path) -> List[float]:
    out = tmp_path / "g3.svg"
    g.export(str(out))
    found: List[float] = []
    for text in re.findall(r"<text[^>]*>([^<]*)</text>", out.read_text("utf-8")):
        value: Optional[float]
        try:
            value = float(text)
        except ValueError:
            continue
        found.append(value)
    return found


def test_3d_axis_shows_the_number_at_its_end(driver: tg.Session, tmp_path: Path) -> None:
    """0 .. 0.3 was numbered up to 0.25 only: 0.3 / 0.05 is 5.999999999999999."""
    for top in (3.0, 0.3, 0.6, 0.7, 1.2, 3e-7):
        g = _peak(driver, y=(0.0, top))
        assert any(math.isclose(v, top, rel_tol=1e-6) for v in _svg_numbers(g, tmp_path)), top


@pytest.mark.parametrize("renderer", ["software", "driver"])
def test_transparent_3d_export_keeps_white_data(
    request: pytest.FixtureRequest, tmp_path: Path, renderer: str
) -> None:
    """Data in the colour of the background became holes."""
    app = request.getfixturevalue("tg_app" if renderer == "software" else "driver")
    m = app.create_matrix(data=[[1.0] * 6 for _ in range(5)] + [[2.0] * 6])
    g = app.plot_3d_matrix(m, style="filled")
    g.set_3d_options(from_color="#0000ff", to_color="#ffffff", coord_style="none", legend=False)
    holes = _export(g, tmp_path, transparent=True).convert("RGBA")
    g.set_3d_options(from_color="#0000ff", to_color="#ff0000")
    full = _export(g, tmp_path, transparent=True).convert("RGBA")

    def opaque(im: Any) -> int:
        return int(im.getchannel("A").point(lambda v: 255 if v else 0).histogram()[255])

    assert full.getpixel((2, 2))[3] == 0
    assert opaque(full) > 2000
    assert opaque(holes) == pytest.approx(opaque(full), rel=0.02)

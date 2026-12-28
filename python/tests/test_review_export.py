"""Live regressions for exported pictures and PowerPoint files (independent review, round 7)."""

from __future__ import annotations

import io
import struct
import zipfile
from pathlib import Path
from typing import Any, Dict, Iterator, List, Tuple

import pytest

import torigraph as tg

# Without a screen the window of a 3D graph is 500 x 400 px, at 96 dpi.
WIDTH_MM = 500 / 96 * 25.4


@pytest.fixture()
def app(tg_app: tg.Session) -> Iterator[tg.Session]:
    tg_app.new_project(force=True)
    yield tg_app
    tg_app.new_project(force=True)


def _surface(app: tg.Session) -> tg.GraphProxy:
    return app.plot_3d_function("sin(x)*cos(y)")


def _curve(app: tg.Session) -> tg.GraphProxy:
    app.create_table(name="T", data={"x": [1, 2, 3], "y": [1, 4, 2]})
    return app.plot_xy("T", "x", ["y"])


def _emf_width_mm(emf: bytes) -> float:
    left, _, right, _ = struct.unpack_from("<4i", emf, 24)
    return (right - left) / 100.0


# -- R7-officeout-2: size of 3D pictures -----------------------------------------------------------


@pytest.mark.parametrize("dpi", [None, 36, 100, 300, 600, 1200])
def test_3d_picture_has_the_same_size_at_every_dpi(
    app: tg.Session, tmp_path: Path, dpi: Any
) -> None:
    """1200 dpi gave the picture of 600 dpi without a word (larger windows: suite 241a)."""
    from PIL import Image

    g = _surface(app)
    res = g.export(tmp_path / "s.png", dpi=dpi)
    with Image.open(tmp_path / "s.png") as im:
        real, width = im.info["dpi"][0], im.width
    assert width / real * 25.4 == pytest.approx(WIDTH_MM, abs=0.6)
    if dpi in (36, 1200):  # out of reach: said, not hidden
        assert str(round(real)) in res["warning"] and str(dpi) in res["warning"]
    else:
        assert "warning" not in res
    res = g.export(tmp_path / "s.emf", dpi=dpi)
    assert _emf_width_mm((tmp_path / "s.emf").read_bytes()) == pytest.approx(WIDTH_MM, abs=0.6)
    assert ("warning" in res) == (dpi in (36, 1200))


def test_3d_picture_on_a_scaled_display(
    torigraph_exe: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """At 200 % display scale the picture had twice the pixels and so twice the size."""
    from PIL import Image, ImageOps

    for name in ("QT_OPENGL", "QT_OPENGL_DLL"):  # the renderer of a normal start
        monkeypatch.delenv(name, raising=False)
    left = []
    for scale in ("1", "2"):
        monkeypatch.setenv("QT_SCALE_FACTOR", scale)
        with tg.launch(exe_path=torigraph_exe, headless=True) as app:
            _surface(app).export(tmp_path / "s.png", dpi=300)
        with Image.open(tmp_path / "s.png") as im:
            assert im.width / im.info["dpi"][0] * 25.4 == pytest.approx(WIDTH_MM, abs=0.6)
            assert im.info["dpi"][0] == pytest.approx(300, abs=1)
            box = ImageOps.invert(im.convert("L")).point(lambda v: 255 if v > 64 else 0).getbbox()
            left.append(box[0])
    # The z axis title is the leftmost thing: the text is as large as without scaling.
    assert left[1] == pytest.approx(left[0], abs=12)


# -- R7-officeout-3: 3D graphs in PowerPoint --------------------------------------------------------


def _emf_picture_width(emf: bytes) -> int:
    """Pixel width of the PNG inside the EMF+ records."""
    at = emf.index(b"\x89PNG")
    return int(struct.unpack_from(">I", emf, at + 16)[0])


def test_3d_graph_on_a_slide_is_not_a_screen_grab(
    torigraph_exe: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """With the graphics driver the slide got the pixels of the window (96 dpi or less)."""
    pytest.importorskip("pptx")
    for name in ("QT_OPENGL", "QT_OPENGL_DLL"):  # the renderer of a normal start
        monkeypatch.delenv(name, raising=False)
    deck = tmp_path / "deck.pptx"
    with tg.launch(exe_path=torigraph_exe, headless=True) as app:
        g = _surface(app)
        app.to_pptx(deck, [g])
        g.export(tmp_path / "s.emf")
    with zipfile.ZipFile(deck) as z:
        slide = [z.read(n) for n in z.namelist() if n.endswith(".emf")]
    assert len(slide) == 1
    for emf in (slide[0], (tmp_path / "s.emf").read_bytes()):
        assert _emf_picture_width(emf) == 1563  # 132.3 mm at 300 dpi
        assert _emf_width_mm(emf) == pytest.approx(WIDTH_MM, abs=0.6)


# -- R7-officeout-4 and 5: formats of 3D graphs -----------------------------------------------------


@pytest.mark.parametrize("ext", ["jpg", "jpeg", "bmp", "png", "tif"])
def test_3d_transparent_background(app: tg.Session, tmp_path: Path, ext: str) -> None:
    """JPEG and BMP cannot be transparent; the background became black instead of white."""
    from PIL import Image

    out = tmp_path / f"s.{ext}"
    _surface(app).export(out, transparent=True)
    with Image.open(out) as im:
        corner = im.convert("RGBA").getpixel((2, 2))
    assert corner == ((0, 0, 0, 0) if ext in ("png", "tif") else (255, 255, 255, 255))


@pytest.mark.parametrize("ext", ["eps", "ps"])
def test_3d_postscript_becomes_pdf(app: tg.Session, tmp_path: Path, ext: str) -> None:
    """The docs promise a PDF and a warning; software OpenGL wrote an empty PostScript page."""
    out = tmp_path / f"s.{ext}"
    res = _surface(app).export(out)
    pdf = tmp_path / f"s.{ext}.pdf"
    assert Path(res["path"]) == pdf and Path(res["actual_path"]) == pdf
    assert "PDF" in res["warning"] and res["format"] == "pdf"
    assert pdf.read_bytes().startswith(b"%PDF")
    assert [p.name for p in tmp_path.iterdir()] == [pdf.name]

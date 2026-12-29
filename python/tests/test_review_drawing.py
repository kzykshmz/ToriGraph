"""Regression tests for reviewed defects in what the program draws: what covers what, what is cut off."""

from __future__ import annotations

import re

import pytest

pytestmark = pytest.mark.app


def _red_columns(img):
    """The pixel columns that hold red, and the length of the red line from its first to its last one."""
    img = img.convert("RGB")
    data = img.tobytes()
    columns = {
        (i // 3) % img.width for i in range(0, len(data), 3) if data[i] > 180 and data[i + 1] < 90 and data[i + 2] < 90
    }
    return len(columns), max(columns) - min(columns) + 1


def _line_and_symbols_on_the_frame(app, front):
    """Black squares on the bottom frame line and a red line that runs over their upper halves."""
    app.new_project(force=True)
    n = 21
    t = app.create_table("T", data={"x": list(range(n)), "points": [0.0] * n, "line": [0.12] * n})
    order = ["points", "line"] if front == "line" else ["line", "points"]
    g = app.plot_xy(t, x_col="x", y_cols=order, style="line")
    p, q = order.index("points"), order.index("line")
    app.call(
        "graph.set_curve_style",
        graph=g.name,
        curve=p,
        line_style="none",
        symbol_style="square",
        symbol_size=14,
        color="#000000",
    )
    app.call("graph.set_curve_style", graph=g.name, curve=q, color="#ff0000", line_width=1.5)
    app.call("graph.set_axis", graph=g.name, axis="y", min=0, max=10)
    app.call("graph.set_axis", graph=g.name, axis="x", min=0, max=20)
    app.call("graph.set_legend", graph=g.name, visible=False)
    return g


@pytest.mark.parametrize("fmt", ["png", "pdf"])
@pytest.mark.parametrize("front", ["line", "points"])
def test_symbols_on_the_frame_stay_behind_later_curves(tg_app, tmp_path, front, fmt):
    """A fit curve ended where the symbols come near the frame: they were drawn after all curves."""
    image = pytest.importorskip("PIL.Image")
    g = _line_and_symbols_on_the_frame(tg_app, front)
    path = tmp_path / f"front.{fmt}"
    g.export(str(path), dpi=200)
    if fmt == "pdf":
        page = pytest.importorskip("pymupdf").open(str(path))[0]
        path = tmp_path / "front_pdf.png"
        page.get_pixmap(dpi=200).save(str(path))
    with image.open(path) as img:
        columns, length = _red_columns(img)
    if front == "line":
        assert columns > 0.98 * length
    else:
        assert columns < 0.8 * length


def test_svg_restores_the_curve_in_front_of_symbols_on_the_frame(tg_app, tmp_path):
    svgs = {}
    for front in ("line", "points"):
        path = tmp_path / f"{front}.svg"
        _line_and_symbols_on_the_frame(tg_app, front).export(str(path))
        svgs[front] = path.read_text(encoding="utf-8")
    svg = svgs["line"]
    clip = re.search(r'<clipPath id="tg_plot_clip_p0"><path clip-rule="nonzero" [^>]*d="([^"]+)"/>', svg)
    assert clip and clip.group(1).count("M") == 21  # one outline a symbol
    inside = svg.split('<g clip-path="url(#tg_plot_clip_p0)">')[1]
    assert "#ff0000" in inside[: inside.index("<polyline")]
    assert "tg_plot_clip_p" not in svgs["points"]
    for text in svgs.values():
        assert text.count("<g") == text.count("</g>")
        assert "#010203" not in text and "#010204" not in text


def test_the_legend_is_in_the_pdf_once(tg_app, tmp_path):
    """Items in front of the symbols are drawn again there; one that does not touch them is not."""
    pymupdf = pytest.importorskip("pymupdf")
    tg_app.new_project(force=True)
    t = tg_app.create_table("T", data={"x": list(range(21)), "abc": [0.0] * 21, "xyz": [5.0] * 21})
    g = tg_app.plot_xy(t, x_col="x", y_cols=["abc", "xyz"], style="line_symbols")
    tg_app.call("graph.set_axis", graph=g.name, axis="y", min=0, max=10)
    path = tmp_path / "legend.pdf"
    g.export(str(path))
    words = [w[4] for w in pymupdf.open(str(path))[0].get_text("words")]
    assert words.count("xyz") == 1


@pytest.mark.parametrize("n", [5, 8, 18, 40])
@pytest.mark.parametrize("preset", ["", "isij_85mm", "lab_slide_83mm"])
def test_the_first_date_label_is_inside_the_page(tg_app, tmp_path, n, preset):
    """The date 2025-12-09 began outside the page when no title of the Y axis made room for it."""
    image = pytest.importorskip("PIL.Image")
    tg_app.new_project(force=True)
    days = [f"2025-12-{d:02d}" for d in range(10, 32)] + [f"2026-01-{d:02d}" for d in range(1, 32)]
    t = tg_app.create_table(
        "D", data={"day": days[:n], "a": [2.0 + i % 5 for i in range(n)], "b": [2.0 + i % 4 for i in range(n)]}
    )
    t.set_meta("day", mode="datetime")
    g = tg_app.plot_xy(t, x_col="day", y_cols=["a", "b"], style="line_symbols")
    if preset:
        g.apply_style_preset(preset)
    path = tmp_path / "dates.png"
    g.export(str(path), dpi=150)
    for w in g.diagnose_layout():
        if w["code"] == "TICK_LABEL_CLIPPED":
            assert w["details"]["bbox_px"][0] >= w["details"]["clip_px"][0], w
    with image.open(path) as img:
        gray = img.convert("L")
        assert min(gray.crop((0, 0, 2, gray.height)).tobytes()) > 200

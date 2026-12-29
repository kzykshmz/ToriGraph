"""Regression tests for the layout of a page at a zoom and for axes that follow others."""

from __future__ import annotations

from pathlib import Path
from typing import Any, Callable, Dict, Tuple

import pytest

import torigraph as tg

Image = pytest.importorskip("PIL.Image")

X = [0.5 * i for i in range(21)]


def _frame(path: Path) -> Tuple[int, ...]:
    """Edges of the plot frame in the picture (its long dark lines) and the picture's size."""
    im = Image.open(path).convert("L").point(lambda v: 255 if v < 128 else 0)
    w, h = im.size
    # the mean of a row or column of a picture reduced to one pixel is the share of dark pixels
    cols = [i for i, v in enumerate(im.resize((w, 1), Image.BOX).getdata()) if v > 0.4 * 255]
    rows = [i for i, v in enumerate(im.resize((1, h), Image.BOX).getdata()) if v > 0.3 * 255]
    assert cols and rows
    return cols[0], cols[-1], rows[0], rows[-1], w, h


@pytest.mark.parametrize(
    ("command", "zooms"),
    [
        pytest.param(lambda g: g.arrange_layers(rows=1, cols=1), (0.5,), id="arrange_layers"),
        pytest.param(lambda g: g.apply_square_frame(), (0.5,), id="square_frame"),
        pytest.param(lambda g: g.set_title("Title", font_size=20), (0.5,), id="set_title"),
        pytest.param(lambda g: g.set_page_size(170, 100), (0.25, 0.5, 1.6, 4), id="set_page_size"),
        pytest.param(lambda g: g.fit_page_to_layers(), (0.5, 1.6, 4), id="fit_page_to_layers"),
    ],
)
def test_page_zoom_is_no_part_of_the_layout(
    tg_app: tg.Session,
    tmp_path: Path,
    command: Callable[[tg.GraphProxy], Any],
    zooms: Tuple[float, ...],
) -> None:
    """R10-annot-1: at 25 % the frame shrank to 2 px. (Edits on a magnified page use its pixels.)"""
    figures: Dict[float, Tuple[int, ...]] = {}
    for zoom in (1, *zooms):
        g = tg_app.plot_xy({"x": X, "y": [v * v for v in X]})
        g.set_page_size(120, 90)
        g.set_page_size(120, 90, zoom=zoom, fit_layers=False)
        command(g)
        assert g.inspect()["page"]["zoom"] == pytest.approx(zoom)
        out = tmp_path / f"{zoom}.png"
        g.export(str(out), dpi=300)
        figures[zoom] = _frame(out)
    assert set(figures.values()) == {figures[1]}, figures


def test_auto_layout_leaves_top_and_right_following_the_data(tg_app: tg.Session) -> None:
    t = tg_app.create_table({"x": [1, 20, 50, 90, 100], "y": [1, 2, 3, 4, 5]}, name="FollowAxes")
    g = tg_app.plot_xy(t, "x", ["y"], style="scatter")
    for axis in ("top", "right"):
        g.set_axis(axis, show_labels=True)
    g.auto_layout()
    t.set_data_dict({"x": [1, 40, 120, 200, 330], "y": [1, 20, 30, 40, 50]})
    axes = g.info()["layers"][0]["axes"]
    assert axes["x"]["max"] >= 330 and axes["y"]["max"] >= 50
    for follower, axis in (("top", "x"), ("right", "y")):
        assert [axes[follower][k] for k in ("min", "max")] == [axes[axis][k] for k in ("min", "max")]


@pytest.mark.parametrize("preset", ["isij_85mm", "lab_slide_83mm"])
@pytest.mark.parametrize("specimens", [2, 3])
def test_result_boxes_do_not_blow_up_the_axes(
    tg_app: tg.Session, preset: str, specimens: int
) -> None:
    """R14-labday-1: three boxes drew 554 MPa on an axis of 5e7, 330 times longer at each call."""
    data: Dict[str, Any] = {}
    for i in range(specimens):
        strain = [0.02 * j * (1 + 0.1 * i) for j in range(600)]
        data[f"e{i}"] = strain
        data[f"s{i}"] = [
            min(700 * e, 480 - 20 * i + 80 * (1 - 2.718 ** (-e / 3))) for e in strain
        ]
    t = tg_app.create_table(data)
    g = tg_app.plot_xy(t, "e0", ["s0"], style="line")
    for i in range(1, specimens):
        g.add_curve(t, f"s{i}", x_col=f"e{i}", style="line")

    def spans() -> Tuple[float, float]:
        axes = g.info()["layers"][0]["axes"]
        return tuple(axes[k]["max"] - axes[k]["min"] for k in ("x", "y"))  # type: ignore[return-value]

    x0, y0 = spans()
    for i in range(specimens):
        g.analyze_tensile(curve=i)
    g.apply_style_preset(preset)
    seen = [spans()]
    for _ in range(3):
        g.auto_layout()
        seen.append(spans())
    g.apply_style_preset(preset)
    seen.append(spans())
    for x, y in seen:
        assert x <= 3.3 * x0 and y <= 3.3 * y0, seen
    assert seen[2] == seen[3], seen

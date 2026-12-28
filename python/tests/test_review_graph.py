"""Live regressions for graph layout and rendering found in the independent review."""

from __future__ import annotations

import datetime as dt
import gzip
import math
import re
import time
from pathlib import Path
from typing import Any, Callable, Dict, Iterator, List, Tuple

import pytest

import torigraph as tg


def test_auto_layout_separates_tick_labels_of_linked_layers(tg_app: tg.Session) -> None:
    """R1-graph-1: the top ln k label and the first label of the linked 1000/T top axis overlap.

    graph.inspect said healthy=true (it only compared labels within one layer), so auto_layout
    had nothing to do and the exported figure kept the overlap that gui_layout_lint reports.
    """
    sample = tg_app.load_sample_dataset("arrhenius_diffusion", auto_plot=False)
    cols = [c["name"] for c in tg_app.table(sample["table"]).info()["columns"]]
    res = tg_app.arrhenius(
        table=sample["table"], temp_col=cols[0], rate_col=cols[1], celsius=False
    )
    g = tg_app.graph(res["graph"])
    try:
        g.isij_style()
        g.auto_layout()
        tg_app.call("graph.apply_style_preset", graph=g.name, preset="lab_slide_83mm")

        before = g.inspect()
        linked = [
            w
            for w in before["warnings"]
            if w["code"] == "TICK_LABEL_COLLISION" and "other_layer" in w["details"]
        ]
        assert len(linked) == 1, before["warnings"]
        assert {linked[0]["layer"], linked[0]["details"]["other_layer"]} == {0, 1}
        assert before["healthy"] is False
        tick_pt = g.info()["layers"][0]["axes"]["y"]["numbers_font_pt"]

        healed = g.auto_layout()
        assert healed["healthy"] is True, healed
        lint = tg_app.gui_layout_lint(graph=g.name)
        assert lint["clean"] is True, lint
        # margin is added on the axis; the tick font of the slide preset stays
        assert g.info()["layers"][0]["axes"]["y"]["numbers_font_pt"] == tick_pt
        assert g.auto_layout()["actions"] == []
    finally:
        tg_app.close_window(g)
        tg_app.close_window(tg_app.table(sample["table"]))


@pytest.fixture()
def rt(tg_app: tg.Session, tmp_path: Path) -> Iterator["RoundTrip"]:
    """An empty project with one table, and helpers that compare a graph before and after."""
    tg_app.new_project(force=True)
    yield RoundTrip(tg_app, tmp_path)
    tg_app.new_project(force=True)


@pytest.fixture(scope="module")
def app_85mm(torigraph_exe: Path, tmp_path_factory: pytest.TempPathFactory) -> Iterator[tg.Session]:
    """A user whose last graph had the page of a journal column, so that new graphs get it too."""
    ini = tmp_path_factory.mktemp("page85mm") / "settings.ini"
    page = {"HasSettings": "true", "PageUnit": 1, "PageWidth": 85, "PageHeight": 85}
    page.update({"PageDpi": 600, "PageZoom": 1.4545454545454548})
    lines = [f"LastGraphSettings\\{key}={value}" for key, value in page.items()]
    ini.write_text("\n".join(["[2DPlots]", *lines, ""]), encoding="utf-8")
    with pytest.MonkeyPatch.context() as env:
        env.setenv("TORIGRAPH_SETTINGS_INI", str(ini))
        with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
            yield app


@pytest.fixture()
def rt_85mm(app_85mm: tg.Session, tmp_path: Path) -> Iterator["RoundTrip"]:
    """The same as rt on a page of 85 mm; the factory page is 640 x 640 px at zoom 1."""
    app_85mm.new_project(force=True)
    yield RoundTrip(app_85mm, tmp_path)
    app_85mm.new_project(force=True)


class RoundTrip:
    def __init__(self, app: tg.Session, tmp_path: Path) -> None:
        self.app = app
        self.path = tmp_path / "rt.sciprj"
        self.table = app.create_table(
            name="RT",
            data={
                "s": list("abcdefgh"),
                "x": [0, 2, 4, 6, 8, 10, 11, 12],
                "y": [1, 5, 3, 7, 2, 8, 4, 6],
                "y2": [2, 3, 2, 3, 4, 5, 6, 1],
                "y3": [10, 20, 50, 40, 60, 30, 70, 35],
            },
        )

    def layer(self, graph: str) -> Dict[str, Any]:
        return self.app.call("graph.get_info", graph=graph)["layers"][0]

    def axis(self, graph: str, axis: str) -> Dict[str, Any]:
        return self.app.call("graph.inspect", graph=graph)["layers"][0]["axes"][axis]

    def after_each_way(self, graph: str, read: Callable[[str], Any]) -> List[Tuple[str, Any]]:
        """``read(graph)`` in the session, in a clone, after an undo and after save and open."""
        seen = [("session", read(graph))]
        self.app.clone_window(graph, f"{graph}_clone")
        seen.append(("clone", read(f"{graph}_clone")))
        self.app.call("app.close_window", name=f"{graph}_clone")
        self.app.call("graph.set_title", graph=graph, title="later edit")
        self.app.undo(graph=graph)
        seen.append(("undo", read(graph)))
        self.app.save_project(str(self.path))
        self.app.open_project(str(self.path), force=True)
        seen.append(("reopen", read(graph)))
        return seen


def _assert_all(seen: List[Tuple[str, Any]], expected: Any) -> None:
    assert seen == [(way, expected) for way, _ in seen]


def test_export_keeps_the_axis_colours(rt_85mm: RoundTrip, tmp_path: Path) -> None:
    """R2-roundtrip-1: an export at page zoom != 1 turned coloured axes black for good."""
    rt = rt_85mm
    g = rt.app.plot_xy(rt.table, "x", "y", graph_name="gc")
    assert g.info()["page_zoom"] != 1.0
    g.set_axis("y", color="#00aa55")
    g.set_axis("x", numbers_color="#aa0055", axis_color="#112233")

    def colours(name: str) -> List[str]:
        axes = rt.layer(name)["axes"]
        return [axes[a][k] for a in ("y", "x") for k in ("axis_color", "numbers_color")]

    chosen = ["#00aa55", "#00aa55", "#112233", "#aa0055"]
    assert colours("gc") == chosen
    for ext in ("png", "svg", "pdf"):
        rt.app.call("graph.export", graph="gc", path=str(tmp_path / f"c.{ext}"))
        assert colours("gc") == chosen, ext
    assert "#00aa55" in (tmp_path / "c.svg").read_text(encoding="utf-8").lower()
    _assert_all(rt.after_each_way("gc", colours), chosen)


def test_right_axis_takes_the_requested_colour(rt: RoundTrip) -> None:
    """R2-roundtrip-6: set_axis(color) on an axis that follows its curve reported ok, unchanged."""
    g = rt.app.plot_xy(rt.table, "x", "y", graph_name="gr")
    rt.app.call(
        "plot.add_curve", graph="gr", table="RT", x_col="x", y_col="y3", right_axis=True
    )
    curve = rt.axis("gr", "right")["axis_color"]
    assert curve != "#00aa55"

    def colours(name: str) -> List[str]:
        a = rt.axis(name, "right")
        return [a["axis_color"], a["numbers_color"], a["title_color"]]

    # as before, the axis follows its curve until a colour is chosen
    rt.app.call("graph.set_curve_style", graph="gr", curve=1, color="#3344aa")
    assert colours("gr") == ["#3344aa"] * 3
    g.set_axis("right", color="#00aa55")
    _assert_all(rt.after_each_way("gr", colours), ["#00aa55"] * 3)
    rt.app.call("graph.sync_axis_color", graph="gr", axis="right", curve=0)
    first = rt.layer("gr")["curves"][0]["color"][:7]
    assert colours("gr") == [first] * 3


def test_curve_on_the_right_axis_keeps_the_left_title(rt: RoundTrip) -> None:
    """R2 lead-1: add_curve(right_axis) cleared the left title until the next undo or reopen."""
    rt.app.plot_xy(rt.table, "x", "y", graph_name="gt")
    rt.app.call(
        "plot.add_curve", graph="gt", table="RT", x_col="x", y_col="y3", right_axis=True
    )

    def titles(name: str) -> List[str]:
        return [rt.axis(name, a)["title"] for a in ("x", "y", "right")]

    _assert_all(rt.after_each_way("gt", titles), ["x", "y", "y3"])


def test_label_rotation_of_every_axis_is_saved(rt: RoundTrip) -> None:
    """R2-roundtrip-7: only the rotation of the X axes was saved, restored and cloned."""
    g = rt.app.plot_double_y(rt.table, "x", "y", "y3", graph_name="gl")
    want = {"x": 30, "y": 45, "right": -45}
    for axis, deg in want.items():
        g.set_axis(axis, label_rotation=deg)
    _assert_all(
        rt.after_each_way("gl", lambda n: {a: rt.axis(n, a)["label_rotation"] for a in want}), want
    )


def test_number_format_of_hidden_labels_is_saved(rt: RoundTrip) -> None:
    """R2 lead-1: hiding the tick labels lost their number format on save and undo."""
    g = rt.app.plot_xy(rt.table, "x", "y", graph_name="gf")
    g.set_axis("y", tick_format="f", precision=3, show_labels=False)

    def state(name: str) -> List[Any]:
        a = rt.axis(name, "y")
        return [a["tick_format"], a["precision"], a["show_labels"]]

    session = state("gf")
    assert session[1:] == [3, False]
    _assert_all(rt.after_each_way("gf", state), session)


def test_chosen_range_of_a_category_axis_is_kept(rt: RoundTrip) -> None:
    """R2-roundtrip-5: the axis showed all the categories again after undo, clone or reopen."""
    g = rt.app.plot_xy(rt.table, "s", "y", style="vertical_bars", graph_name="gb")
    g.set_axis("x", min=2.5, max=6.5)

    def limits(name: str) -> List[float]:
        a = rt.axis(name, "x")
        return [a["min"], a["max"]]

    _assert_all(rt.after_each_way("gb", limits), [2.5, 6.5])

    rt.app.call("plot.box", table="RT", cols=["y", "y2", "y3"], graph_name="gx")
    rt.app.call("graph.set_axis", graph="gx", axis="x", min=1.5, max=3.5)
    _assert_all(rt.after_each_way("gx", limits), [1.5, 3.5])

    # labels set on an axis with a chosen numeric range still show all the categories
    n = rt.app.plot_xy(rt.table, "x", "y", graph_name="gn")
    n.set_axis("x", min=0, max=50)
    rt.app.call("graph.set_category_labels", graph="gn", axis="x", labels=["a", "b", "c"])
    _assert_all(rt.after_each_way("gn", limits), [0.5, 3.5])


def test_curve_added_to_a_category_axis_is_not_cut_off(rt: RoundTrip) -> None:
    """R2-roundtrip-5: numeric points outside the categories were hidden after undo or open."""
    rt.app.call("plot.box", table="RT", cols=["y", "y2"], graph_name="kx")
    rt.app.plot_xy(rt.table, "s", "y", style="vertical_bars", graph_name="kb")

    def limits(name: str) -> List[float]:
        a = rt.axis(name, "x")
        return [a["min"], a["max"]]

    assert limits("kx") == [0.5, 2.5] and limits("kb") == [0.5, 8.5]
    for name in ("kx", "kb"):
        rt.app.call(
            "plot.add_curve", graph=name, table="RT", x_col="x", y_col="y3", right_axis=True
        )
        _assert_all(rt.after_each_way(name, limits), [-0.5, 12.5])


def test_bars_keep_their_side_after_reopen(rt: RoundTrip) -> None:
    """R2-roundtrip-11: opening laid the bars of a group out again in curve order."""

    def bars(name: str) -> List[Tuple[str, int, int]]:
        return [(c["title"], c["bar_gap"], c["bar_offset"]) for c in rt.layer(name)["curves"]]

    for name, style in (("gv", "vertical_bars"), ("gh", "horizontal_bars")):
        rt.app.plot_xy(rt.table, "s", ["y", "y2", "y3"], style=style, graph_name=name)
        rt.app.call("graph.move_curve", graph=name, curve=0, direction="top")
        moved = bars(name)
        assert len({b[2] for b in moved}) == 3
        _assert_all(rt.after_each_way(name, bars), moved)

        rt.app.call("graph.set_curve_style", graph=name, curve=1, bar_gap=60, bar_offset=7)
        chosen = bars(name)
        assert chosen[1][1:] == (60, 7)
        _assert_all(rt.after_each_way(name, bars), chosen)


def test_category_labels_give_the_same_axis_title_at_once_and_after_reopen(rt: RoundTrip) -> None:
    """R2-roundtrip-12: the automatic title vanished only when the project was opened again."""

    def title(name: str) -> str:
        return rt.axis(name, "x")["title"]

    for name, typed in (("g1", None), ("g2", "Alloy")):
        g = rt.app.plot_xy(rt.table, "x", "y", style="vertical_bars", graph_name=name)
        if typed:
            g.set_axis("x", title=typed)
        rt.app.call("graph.set_category_labels", graph=name, axis="x", labels=["a", "b"])
        _assert_all(rt.after_each_way(name, title), typed or "")


def test_placeholder_titles_without_table_curves_are_kept(rt: RoundTrip) -> None:
    """R2 lead-1: "X Axis Title" of an empty layer or a function graph vanished on opening."""
    rt.app.plot_xy(rt.table, "x", "y", graph_name="ge")
    rt.app.call("graph.add_layer", graph="ge")

    def titles(name: str) -> List[str]:
        axes = rt.app.call("graph.get_info", graph=name)["layers"][1]["axes"]
        return [axes["x"]["title"], axes["y"]["title"]]

    session = titles("ge")
    assert all(session)
    _assert_all(rt.after_each_way("ge", titles), session)


def test_polar_curves_keep_their_order(rt: RoundTrip) -> None:
    """R2-roundtrip-10: the added curve moved before the polar one, but the legend did not."""
    rt.app.call("plot.polar", table="RT", theta_col="x", r_col="y", graph_name="gp")
    rt.app.call("plot.add_curve", graph="gp", table="RT", x_col="x", y_col="y3")
    rt.app.call("graph.set_curve_style", graph="gp", curve=1, symbol_skip=3)
    rt.app.call("graph.set_curve_style", graph="gp", curve=0, color="#aa0055")

    def order(name: str) -> List[Any]:
        layer = rt.layer(name)
        return [(c["title"], c["color"]) for c in layer["curves"]] + [layer["legend_text"]]

    session = order("gp")
    assert [t for t, _ in session[:2]] == ["y", "RT_y3"]
    _assert_all(rt.after_each_way("gp", order), session)

    # reading the polar series put the legend back to the top right and showed it
    def legend(name: str) -> Tuple[Any, Any]:
        leg = rt.app.call("graph.inspect", graph=name)["layers"][0]["legend"]
        return leg["visible"], leg["bbox_px"][:2] if leg["visible"] else None

    rt.app.call("graph.set_legend", graph="gp", position="top_left")
    place = legend("gp")
    for way, seen in rt.after_each_way("gp", legend):
        assert seen[0] is True, way
        assert seen[1] == pytest.approx(place[1], abs=4), way
    rt.app.call("graph.set_legend", graph="gp", visible=False)
    assert [seen[0] for _, seen in rt.after_each_way("gp", legend)] == [False] * 4


def test_hidden_category_labels_stay_hidden(rt: RoundTrip) -> None:
    """R2 lead-1: hidden tick labels of a category axis were shown again."""
    rt.app.plot_xy(rt.table, "s", "y", style="vertical_bars", graph_name="hc")
    rt.app.call("plot.box", table="RT", cols=["y", "y2"], graph_name="hb")
    for name in ("hc", "hb"):
        rt.app.call("graph.set_axis", graph=name, axis="x", show_labels=False)
        _assert_all(rt.after_each_way(name, lambda n: rt.axis(n, "x")["show_labels"]), False)


def test_colour_bar_title_set_on_the_axis_is_kept(rt: RoundTrip) -> None:
    """R2 lead-1: the bar of a colour-mapped scatter plot went back to the column name."""
    g = rt.app.plot_color_scatter(rt.table, "x", "y", "y2", graph_name="cs")
    g.set_axis("right", title="Depth")
    _assert_all(rt.after_each_way("cs", lambda n: rt.axis(n, "right")["title"]), "Depth")


def test_axis_of_a_colour_bar_keeps_its_settings(rt: RoundTrip) -> None:
    """R2 lead-1: hiding the axis or its numbers, or another font, was lost on undo and open."""
    rt.app.create_matrix(name="RC", data=[[i * j for j in range(5)] for i in range(6)])
    rt.app.call("plot.matrix", matrix="RC", style="colormap", graph_name="b1")
    rt.app.plot_color_scatter(rt.table, "x", "y", "y2", graph_name="b2")

    def state(name: str) -> List[Any]:
        a = rt.axis(name, "right")
        fonts = rt.app.call("graph.get_info", graph=name)["layers"][0]["axes"]["right"]
        return [a["enabled"], a["show_labels"], fonts["numbers_font_family"]]

    font = "Times New Roman"
    for name in ("b1", "b2"):
        assert state(name) == [True, True, "Arial"]
        rt.app.call("graph.set_axis", graph=name, axis="right", font_family=font)
        _assert_all(rt.after_each_way(name, state), [True, True, font])
        rt.app.call("graph.set_axis", graph=name, axis="right", show_labels=False)
        _assert_all(rt.after_each_way(name, state), [True, False, font])
        rt.app.call("graph.set_axis", graph=name, axis="right", enabled=False)
        _assert_all(rt.after_each_way(name, lambda n: state(n)[0]), False)


@pytest.mark.parametrize("page", ["rt", "rt_85mm"])
def test_contour_plot_looks_the_same_after_reopen(
    request: pytest.FixtureRequest, tmp_path: Path, page: str
) -> None:
    """R2 lead-1: the colours of a new contour plot and the number of hidden levels changed.

    R5b lead-6: on the factory page a color bar also changed the shape of the frame until then.
    """
    rt = request.getfixturevalue(page)
    m = rt.app.create_matrix(
        name="RM", data=[[(i - 5) * (j - 4) / 4 for j in range(9)] for i in range(10)]
    )
    assert m is not None
    rt.app.call("plot.matrix", matrix="RM", style="contour", levels=9, graph_name="ct")
    rt.app.call("plot.matrix", matrix="RM", style="colormap", levels=9, graph_name="cm")
    # both states are read after opening a project once, so that only the content can differ
    shots = []
    for i in range(2):
        for name in ("ct", "cm"):
            rt.app.call("graph.set_colorbar", graph=name, show_contour_lines=False)
            rt.app.call("graph.set_colorbar", graph=name, show_contour_lines=True)
            f = tmp_path / f"{name}{i}.svg"
            rt.app.call("graph.export", graph=name, path=str(f))
            shots.append(f.read_text(encoding="utf-8"))
            rt.app.call("graph.set_colorbar", graph=name, show_contour_lines=False)
        rt.app.save_project(str(rt.path))
        rt.app.open_project(str(rt.path), force=True)
    assert shots[0].count("<p") == shots[2].count("<p")
    assert shots[0] == shots[2]
    assert shots[1] == shots[3]


def test_remove_curve_rescales_at_once(rt: RoundTrip) -> None:
    """R2 lead-2: the axes kept the range of the removed curve until the next undo or reopen."""
    rt.app.plot_xy(rt.table, "x", ["y", "y3"], graph_name="gd")
    rt.app.call("plot.remove_curve", graph="gd", curve=1)

    def limits(name: str) -> List[float]:
        a = rt.axis(name, "y")
        return [a["min"], a["max"]]

    assert limits("gd")[1] < 20
    _assert_all(rt.after_each_way("gd", limits), limits("gd"))


def test_legend_outside_a_narrow_page_leaves_the_plot_its_width(rt_85mm: RoundTrip) -> None:
    """R2-roundtrip-9: the plot shrank to a few pixels and the X range changed."""
    rt = rt_85mm

    def state(name: str) -> Tuple[Any, Any]:
        layer = rt.layer(name)
        limits = {a: (layer["axes"][a]["min"], layer["axes"][a]["max"]) for a in ("x", "top")}
        canvas = rt.app.call("graph.inspect", graph=name)["layers"][0]["canvas_rect_px"]
        return limits, canvas[2]

    for name, size in (("w1", None), ("w2", (60, 50))):
        g = rt.app.plot_xy(rt.table, "x", "y", graph_name=name)
        rt.app.call(
            "plot.add_curve", graph=name, table="RT", x_col="x", y_col="y3", right_axis=True
        )
        if size:
            rt.app.call(
                "graph.set_page_size", graph=name, width=size[0], height=size[1], unit="mm"
            )
        limits, width = state(name)
        page = g.info()["page_width"]
        g.set_legend(position="outside_right")
        new_limits, new_width = state(name)
        assert new_limits == limits
        assert g.info()["page_width"] > page
        assert new_width >= 0.75 * width, (name, width, new_width)
        rt.app.undo(graph=name)
        assert g.info()["page_width"] == pytest.approx(page)
        undone_limits, undone_width = state(name)
        assert undone_limits == limits
        if not size:  # on a tiny page any later edit lays the Y numbers out again
            assert undone_width == pytest.approx(width, abs=3)

    # a page with enough room keeps its size
    wide = rt.app.plot_xy(rt.table, "x", "y", graph_name="w3")
    rt.app.call("graph.set_page_size", graph="w3", width=170, height=85, unit="mm")
    wide.set_legend(position="outside_right")
    assert wide.info()["page_width"] == pytest.approx(170)


def test_axis_of_a_colour_bar_keeps_ticks_and_range(rt: RoundTrip) -> None:
    """R3a lead-1: the ticks and a range or step set by hand were reset by undo and open."""
    rt.app.create_matrix(name="RC", data=[[i * j for j in range(5)] for i in range(6)])
    rt.app.call("plot.matrix", matrix="RC", style="colormap", graph_name="b1")
    rt.app.plot_color_scatter(rt.table, "x", "y", "y2", graph_name="b2")

    def ticks(name: str) -> List[Any]:
        a = rt.axis(name, "right")
        return [a["show_ticks"], rt.layer(name)["axes"]["right"]["ticks_style"]]

    def scale(name: str) -> List[Any]:
        a = rt.layer(name)["axes"]["right"]
        return [round(a["min"], 9), round(a["max"], 9), round(a["step"], 9)]

    for name in ("b1", "b2"):
        for style in ({"show_ticks": False}, {"show_ticks": True, "ticks_inward": True}):
            rt.app.call("graph.set_axis", graph=name, axis="right", **style)
            chosen = ticks(name)
            assert chosen == [style["show_ticks"], 3 if style["show_ticks"] else 0]
            _assert_all(rt.after_each_way(name, ticks), chosen)
        full = scale(name)
        rt.app.call("graph.set_axis", graph=name, axis="right", step=(full[1] - full[0]) / 2)
        halves = scale(name)
        assert halves[2] == (full[1] - full[0]) / 2
        _assert_all(rt.after_each_way(name, scale), halves)
        rt.app.call("graph.set_axis", graph=name, axis="right", min=1, max=4)
        part = scale(name)
        assert part[:2] == [1, 4]
        _assert_all(rt.after_each_way(name, scale), part)
        rt.app.call("graph.set_axis", graph=name, axis="right", scale="log", inverted=True)
        kind = rt.layer(name)["axes"]["right"]
        assert kind["scale"] == "log10" and kind["inverted"]
        _assert_all(
            rt.after_each_way(name, lambda n: (scale(n), rt.layer(n)["axes"]["right"]["scale"])),
            (scale(name), "log10"),
        )
        _assert_all(
            rt.after_each_way(name, lambda n: rt.layer(n)["axes"]["right"]["inverted"]), True
        )


def test_colour_bar_keeps_its_colours_when_only_part_of_it_is_shown(
    rt: RoundTrip, tmp_path: Path
) -> None:
    """R3a lead-1: every colour was squeezed into the shown range, next to the wrong numbers."""
    rt.app.create_matrix(name="RC", data=[[i * j for j in range(5)] for i in range(6)])
    rt.app.call("plot.matrix", matrix="RC", style="colormap", graph_name="b1")
    rt.app.plot_color_scatter(rt.table, "x", "y", "y2", graph_name="b2")

    def bar(name: str) -> List[Tuple[float, str]]:
        f = tmp_path / f"{name}.svg"
        rt.app.call("graph.export", graph=name, path=str(f))
        gradient = f.read_text(encoding="utf-8").split("<linearGradient")[1]
        stops = re.findall(r'offset="([^"]+)"[^>]*stop-color="([^"]+)"', gradient)
        return [(float(at), colour) for at, colour in stops]

    for name in ("b1", "b2"):
        full = bar(name)
        axis = rt.layer(name)["axes"]["right"]
        middle = (axis["min"] + axis["max"]) / 2
        rt.app.call("graph.set_axis", graph=name, axis="right", min=axis["min"], max=middle)
        half = bar(name)
        assert half[0][1] == full[0][1]
        assert half[-1][1] == dict(full)[0.5] != full[-1][1]


def test_polar_axes_shown_by_the_user_are_kept(rt: RoundTrip) -> None:
    """R3a lead-2: undo, a clone and open switched the axes and the grid of a polar plot off."""
    rt.app.call("plot.polar", table="RT", theta_col="x", r_col="y", graph_name="pa")

    def state(name: str) -> Dict[str, Any]:
        axes = rt.layer(name)["axes"]
        out: Dict[str, Any] = {
            a: [
                rt.axis(name, a)["enabled"],
                rt.axis(name, a)["show_ticks"],
                axes[a]["ticks_style"],
                round(axes[a]["min"], 9),
                round(axes[a]["max"], 9),
            ]
            for a in ("x", "y", "right", "top")
        }
        out["grid"] = rt.app.call("graph.inspect", graph=name)["layers"][0]["grid"]
        return out

    fresh = state("pa")
    _assert_all(rt.after_each_way("pa", state), fresh)
    rt.app.call("graph.set_axis", graph="pa", axis="x", enabled=True, min=-5, max=5)
    rt.app.call("graph.set_axis", graph="pa", axis="y", enabled=True, show_ticks=False)
    rt.app.call("graph.set_axis", graph="pa", axis="right", enabled=True, ticks_inward=False)
    rt.app.call("graph.set_grid", graph="pa", x_major=True, y_major=True)
    chosen = state("pa")
    assert chosen["x"][0] and chosen["x"][3:] == [-5, 5]
    assert chosen["y"][:2] == [True, False] and chosen["right"][0]
    _assert_all(rt.after_each_way("pa", state), chosen)


def test_polar_symbol_size_is_kept_before_the_symbol_is_chosen(rt: RoundTrip) -> None:
    """R3a lead-2: the size of a symbol that is not drawn yet came back as 0."""
    rt.app.call("plot.polar", table="RT", theta_col="x", r_col="y", graph_name="ps")
    rt.app.call("graph.set_curve_style", graph="ps", curve=0, symbol_size=13)

    def size(name: str) -> float:
        return rt.layer(name)["curves"][0]["symbol_size"]

    assert size("ps") == 13
    _assert_all(rt.after_each_way("ps", size), 13)


def test_inset_of_a_polar_plot_keeps_its_curve(rt: RoundTrip) -> None:
    """R3a lead-2: the polar curve in the inset was not saved, so undo and open deleted it."""
    rt.app.call("plot.polar", table="RT", theta_col="x", r_col="y", graph_name="pi")
    rt.app.call("graph.set_curve_style", graph="pi", curve=0, color="#aa0055", line_width=3)
    rt.app.call("plot.add_curve", graph="pi", table="RT", x_col="x", y_col="y3")
    rt.app.call("graph.add_inset_layer", graph="pi")

    def curves(name: str) -> List[Any]:
        layers = rt.app.call("graph.get_info", graph=name)["layers"]
        keys = ("title", "type", "color", "line_width", "line_style", "points", "x_min", "y_max")
        return [[c.get(k) for k in keys] for c in layers[1]["curves"]]

    before = curves("pi")
    assert len(before) == 2 and before[0][2] == "#aa0055"
    _assert_all(rt.after_each_way("pi", curves), before)


def test_black_text_background_is_drawn_and_saved(rt: RoundTrip, tmp_path: Path) -> None:
    """R3a lead-4: a text without a background reports black, so asking for black did nothing."""
    pixels = {}
    for name, kwargs in (("tn", {}), ("tb", {"background_color": "#000000"})):
        g = rt.app.plot_xy(rt.table, "x", "y", graph_name=name)
        g.add_text("Note", 3, 6, color="#ffffff", font_size=20, **kwargs)

        def svg(graph: str) -> str:
            f = tmp_path / f"{graph}.svg"
            rt.app.call("graph.set_title", graph=graph, title="same")
            rt.app.call("graph.export", graph=graph, path=str(f))
            return f.read_text(encoding="utf-8")

        shots = [svg(name)]
        rt.app.call("graph.set_title", graph=name, title="later edit")
        rt.app.undo(graph=name)
        shots.append(svg(name))
        rt.app.save_project(str(rt.path))
        rt.app.open_project(str(rt.path), force=True)
        shots.append(svg(name))
        pixels[name] = [s.count('fill="#000000"') for s in shots]
    assert pixels["tb"] == [n + 1 for n in pixels["tn"]], pixels
    script = rt.app.call("graph.to_python", graph="tb")
    assert "background_color='#000000'" in str(script), script


# --- One table-driven test for every plot type: data x 10^k gives the same picture ---------------
# Thresholds such as "span <= 1e-12" or "max(1.0, span)" assume data of order 1. New plot types
# belong in this table: builder(app, sx, sy) plus the unit ("x", "y" or "1") of the x and y axes.
_SCALES = (1e-18, 1e-15, 1e-12, 1e-6, 1e6, 1e12)
_SX = [float(i) for i in range(1, 13)]
_SA = [17.0, 14.0, 15.0, 12.0, 11.0, 9.0, 8.0, 6.0, 7.0, 4.0, 3.0, 2.0]
_SB = [12.0, 9.0, 10.0, 8.0, 7.0, 5.0, 6.0, 4.0, 5.0, 3.0, 2.0, 1.0]
_SV = [5 + 1.7 * math.sin(2.3 * i) * math.cos(0.7 * i) for i in range(40)] + [12.0, 14.0, -3.0]


def _mul(values: List[float], f: float) -> List[float]:
    return [v * f for v in values]


def _xy(app: tg.Session, sx: float, sy: float) -> Any:
    data = {"x": _mul(_SX, sx), "a": _mul(_SA, sy), "b": _mul(_SB, sy), "e": [0.5 * sy] * 12}
    return app.create_table("Scale", data=data)


def _values(app: tg.Session, sy: float) -> Any:
    data = {"v": _mul(_SV, sy), "w": _mul(_SV[::-1], 2 * sy)}
    return app.create_table("Scale", data=data)


def _polar(app: tg.Session, sx: float, sy: float) -> Any:
    theta = [10.0 * i for i in range(36)]
    r = [sy * (2 + math.cos(math.radians(t))) for t in theta]
    return app.plot_polar(app.create_table("Scale", data={"t": theta, "r": r}), 0, 1)


def _matrix(app: tg.Session, sx: float, sy: float, z: float = 1.0) -> Any:
    rows = [
        [z * (0.01 + math.exp(-((i - 5) ** 2 + (j - 7) ** 2) / 9.0)) for i in range(12)]
        for j in range(10)
    ]
    return app.create_matrix(rows, x_min=0, x_max=11 * sx, y_min=0, y_max=9 * sy)


def _then(make: Callable[..., Any], step: Callable[..., Any]) -> Callable[..., Any]:
    def build(app: tg.Session, sx: float, sy: float) -> Any:
        g = make(app, sx, sy)
        step(g, sx, sy)
        return g

    return build


def _style(style: str) -> Callable[..., Any]:
    return lambda app, sx, sy: app.plot_xy(_xy(app, sx, sy), "x", ["a", "b"], style=style)


def _bars(method: str, **kw: Any) -> Callable[..., Any]:
    return lambda app, sx, sy: getattr(app, method)(_xy(app, sx, sy), "x", ["a", "b"], **kw)


def _dist(method: str, cols: Any, **kw: Any) -> Callable[..., Any]:
    return lambda app, sx, sy: getattr(app, method)(_values(app, sy), cols, **kw)


_line = _style("line")
_SCALE_CASES: Dict[str, Tuple[Callable[..., Any], str, str]] = {
    "line": (_line, "x", "y"),
    "line_symbol": (_style("line_symbol"), "x", "y"),
    "area": (_style("area"), "x", "y"),
    "error_bars": (
        lambda app, sx, sy: app.plot_xy(_xy(app, sx, sy), "x", "a", y_err_col="e"),
        "x",
        "y",
    ),
    "bars": (_bars("plot_bars"), "x", "y"),
    "bars_h": (_bars("plot_bars", horizontal=True), "y", "x"),
    "stacked": (_bars("plot_stacked_bars"), "x", "y"),
    "stacked_h": (_bars("plot_stacked_bars", horizontal=True), "y", "x"),
    "waterfall": (_bars("plot_waterfall", x_offset_pct=5), "x", "y"),
    "stack_auto_gap": (
        _then(_line, lambda g, sx, sy: g.set_stack_offsets(mode="auto_gap", y_offset_pct=20)),
        "x",
        "y",
    ),
    "stack_uniform": (
        _then(_line, lambda g, sx, sy: g.set_stack_offsets(mode="uniform", y_offset_pct=20)),
        "x",
        "y",
    ),
    "double_y": (
        lambda app, sx, sy: app.plot_double_y(_xy(app, sx, sy), "x", "a", "b"),
        "x",
        "y",
    ),
    "polar": (_polar, "y", "y"),
    "histogram": (_dist("plot_histogram", "v"), "y", "1"),
    "box": (_dist("plot_box", ["v", "w"], show_points=True), "1", "y"),
    "box_notched": (_dist("plot_box", ["v", "w"], notched=True), "1", "y"),
    "violin": (_dist("plot_violin", ["v", "w"]), "1", "y"),
    "qq": (_dist("plot_qq", "v"), "1", "y"),
    "ternary": (
        lambda app, sx, sy: app.plot_ternary(
            app.create_table(
                "Scale", data={"a": _mul(_SA, sy), "b": _mul(_SB, sy), "c": _mul(_SX, sy)}
            ),
            0,
            1,
            2,
        ),
        "1",
        "1",
    ),
    "color_scatter": (
        lambda app, sx, sy: app.plot_color_scatter(_xy(app, sx, sy), "x", "a", "b"),
        "x",
        "y",
    ),
    "density": (
        lambda app, sx, sy: app.plot_density2d(_values(app, sy), "v", "w", bins_x=8, bins_y=8),
        "y",
        "y",
    ),
    "heatmap_xy": (lambda app, sx, sy: app.plot_matrix(_matrix(app, sx, sy)), "x", "y"),
    "heatmap_z": (lambda app, sx, sy: app.plot_matrix(_matrix(app, 1, 1, sy)), "1", "1"),
    "contour_z": (
        lambda app, sx, sy: app.plot_matrix(_matrix(app, 1, 1, sy), style="contour"),
        "1",
        "1",
    ),
    "reference_lines": (
        _then(
            _line,
            lambda g, sx, sy: (
                g.add_reference_line(8 * sy),
                g.add_reference_line(4 * sx, "vertical"),
            ),
        ),
        "x",
        "y",
    ),
    "band": (
        _then(
            _line,
            lambda g, sx, sy: g.add_shaded_band(_mul(_SX, sx), _mul(_SB, sy), _mul(_SA, 1.2 * sy)),
        ),
        "x",
        "y",
    ),
    "flat_band": (
        _then(
            _line,
            lambda g, sx, sy: g.add_shaded_band(_mul(_SX, sx), [20 * sy] * 12, [20 * sy] * 12),
        ),
        "x",
        "y",
    ),
    "y_break": (
        _then(_line, lambda g, sx, sy: g.set_axis_break("y", start=5 * sy, end=10 * sy)),
        "x",
        "y",
    ),
    "x_break": (
        _then(_line, lambda g, sx, sy: g.set_axis_break("x", start=5 * sx, end=8 * sx)),
        "x",
        "y",
    ),
    "log_log": (
        _then(
            _line,
            lambda g, sx, sy: (g.set_axis("x", scale="log10"), g.set_axis("y", scale="log10")),
        ),
        "x",
        "y",
    ),
    "inset": (
        _then(_line, lambda g, sx, sy: g.add_inset(3 * sx, 6 * sx, 2 * sy, 10 * sy)),
        "x",
        "y",
    ),
    "inset_auto": (_then(_line, lambda g, sx, sy: g.add_inset()), "x", "y"),
    "linked_1/x": (
        _then(_line, lambda g, sx, sy: g.add_linked_layer(link_x=True, x_formula="1/x")),
        "x",
        "y",
    ),
    "isij_preset": (
        _then(_bars("plot_bars"), lambda g, sx, sy: g.apply_style_preset("isij_85mm")),
        "x",
        "y",
    ),
    "auto_layout": (_then(_line, lambda g, sx, sy: g.auto_layout()), "x", "y"),
    "paired": (
        lambda app, sx, sy: app.graph(app.paired_plot(_values(app, sy), "v", "w")["graph"]),
        "1",
        "y",
    ),
}


@pytest.mark.parametrize("case", sorted(_SCALE_CASES))
def test_plot_does_not_depend_on_the_size_of_the_data(
    rt: RoundTrip, tmp_path: Path, case: str
) -> None:
    """R3 lead-1: absolute thresholds made plots of data around 1e-12 and smaller wrong."""
    make, x_unit, y_unit = _SCALE_CASES[case]
    # the numbers below do not show these; compare the picture on the same axes as well
    picture = case in ("violin", "heatmap_z", "contour_z", "heatmap_xy")
    if picture:
        image = pytest.importorskip("PIL.Image")
        chops = pytest.importorskip("PIL.ImageChops")
    reference: Dict[str, List[float]] = {}

    def shoot(sx: float, sy: float) -> Tuple[Dict[str, List[float]], Any]:
        """Axis ranges and curve extents in units of the scale, and the plotted area."""
        unit = {"x": sx, "y": sy, "1": 1.0}
        shot = None
        g = make(rt.app, sx, sy)
        ranges: Dict[str, List[float]] = {}
        for n, layer in enumerate(g.inspect()["layers"]):
            for key, u in (("x", x_unit), ("y", y_unit)):
                ax = layer["axes"][key]
                f = unit[u]
                if case == "linked_1/x" and n == 1:  # empty layer: only its x axis follows
                    f = 1 / sx if key == "x" else 1.0
                ranges[f"{n}.{key}"] = [ax["min"] / f, ax["max"] / f]
                for c in layer["curves"]:
                    b = c["data_bounds"]
                    name = f"{n}.curve{c['index']}.{key}"
                    if c[f"{key}_axis"] == key and b.get(f"{key}_min") is not None:
                        ranges[name] = [b[f"{key}_min"] / f, b[f"{key}_max"] / f]
                if picture:
                    lo, hi = reference.get(f"{n}.{key}", ranges[f"{n}.{key}"])
                    g.set_axis(key, min=lo * f, max=hi * f, layer=n)
        if picture:
            # a page of a fixed size is exported whole, so that the place of the frame is known
            rt.app.call("graph.set_page_size", graph=g.name, width=85, height=85, unit="mm")
            for key in ("x", "y", "right"):
                g.set_axis(key, show_labels=False, title="")
            info = g.inspect()
            path = tmp_path / "s.png"
            g.export(str(path), dpi=100)
            with image.open(path) as im:
                zoom = im.width / info["page"]["width_px"]
                x, y, w, h = (v * zoom for v in info["layers"][0]["canvas_rect_px"])
                box = (int(x) + 2, int(y) + 2, int(x + w) - 2, int(y + h) - 2)
                shot = im.convert("L").crop(box).resize((40, 40), image.BOX)
        rt.app.new_project(force=True)
        return ranges, shot

    ranges1, shot1 = shoot(1.0, 1.0)
    reference.update(ranges1)
    problems = []
    for sx, sy in [(1.0, f) for f in _SCALES] + [(f, 1.0) for f in _SCALES]:
        if (sx != 1.0 and "x" not in (x_unit, y_unit)) or (case == "linked_1/x" and sx > 1):
            continue
        ranges, shot = shoot(sx, sy)
        assert ranges.keys() == ranges1.keys()
        for name, (lo1, hi1) in ranges1.items():
            lo, hi = ranges[name]
            span = hi1 - lo1
            # Wide tick labels leave less room, so an automatic axis may get coarser ticks and end
            # later; the curves stay. A histogram may get one empty bin more (rounding).
            slack = 1e-6 * max(abs(lo1), abs(hi1)) if "curve" in name else 20 * span
            slack = 0.2 * span if case == "histogram" else slack
            if abs(lo - lo1) > slack or abs(hi - hi1) > slack or hi - lo < 0.2 * span:
                problems.append(f"({sx:g}, {sy:g}) {name}: {[lo1, hi1]} -> {[lo, hi]}")
        if picture:
            hist = chops.difference(shot1, shot).histogram()
            diff = sum(i * c for i, c in enumerate(hist)) / (255 * sum(hist))
            if diff > 0.05:
                problems.append(f"({sx:g}, {sy:g}): {100 * diff:.1f} % of the picture differs")
    assert not problems, "\n".join(problems)


def test_small_stack_offsets_and_polar_radii_are_saved(rt: RoundTrip) -> None:
    """R3-sdk-8 / R3-layout3d-4: offsets below 1e-15 and radii below 1e-6 were lost or replaced."""
    x = [1, 2, 3, 4]
    data = {"x": x, "a": _mul([3, 8, 5, 11], 1e-17), "b": _mul([2, 9, 4, 7], 1e-17)}
    t = rt.app.create_table("Small", data=data)
    rt.app.plot_waterfall(t, "x", ["a", "b"], graph_name="wf")

    def second(name: str) -> List[float]:
        c = rt.app.call("graph.get_info", graph=name)["layers"][0]["curves"][1]
        return [c["y_min"], c["y_max"]]

    seen = second("wf")
    assert seen[0] > 5e-17, "no offset"
    for way, got in rt.after_each_way("wf", second):
        assert got == pytest.approx(seen, rel=1e-6, abs=0), way

    t = rt.app.create_table("Pol", data={"t": [0, 90, 180, 270], "r": _mul(x, 1e-9)})
    rt.app.plot_polar(t, 0, 1, graph_name="po")

    def axis(name: str) -> List[float]:
        a = rt.axis(name, "y")
        return [a["min"], a["max"]]

    first = axis("po")
    assert 4e-9 < first[1] < 1e-8
    for way, got in rt.after_each_way("po", axis):
        assert got == pytest.approx(first, rel=1e-9, abs=0), way


@pytest.mark.parametrize("horizontal", [False, True])
def test_stacked_bars_leave_out_rows_without_x(rt: RoundTrip, horizontal: bool) -> None:
    """R3-layout3d-2 / R3-sdk-4: a row without X became a bar at x = row number."""
    none = [None] * 7

    def shown(method: str, data: Dict[str, Any]) -> Tuple[Any, List[str]]:
        t = rt.app.create_table("Stk", data=data)
        # no legend: the room the graphs make for it differs
        g = getattr(rt.app, method)(t, 0, [1, 2], horizontal=horizontal, legend=False)
        layer = g.inspect()["layers"][0]
        ax = layer["axes"]["y" if horizontal else "x"]
        points = {c["points"] for c in layer["curves"]}
        rt.app.close_window(g)
        rt.app.close_window(t)
        return points, [s for s in ax["tick_labels"] if s] + [ax["min"]]

    for x in ([300, 400, None, 600], [100, 200, 300, None] + none):
        full = [10, 20, 30, 40] + [None] * (len(x) - 4)
        data = {"T": x, "A": full, "B": full[::-1] if len(x) == 4 else full}
        stacked = shown("plot_stacked_bars", data)
        assert stacked == shown("plot_bars", data)
        assert stacked[0] == {3}
    names = {"T": ["p", "q", "r"] + [""] * 7, "A": [1, 2, 3] + none, "B": [2, 2, 2] + none}
    stacked = shown("plot_stacked_bars", names)
    assert stacked == shown("plot_bars", names)
    assert stacked[1][:3] == ["p", "q", "r"] and len(stacked[1]) == 4
    # without any X column the row number stays
    g = rt.app.plot_stacked_bars(
        rt.app.create_table("Num", data={"n": [1, 2, 3], "A": [1, 2, 3], "B": [4, 5, 6]}), 0, [1, 2]
    )
    assert g.inspect()["layers"][0]["curves"][0]["points"] == 3


@pytest.mark.parametrize("kind", ["polar", "ternary"])
def test_axes_shown_on_a_polar_or_ternary_plot_survive_a_curve_change(
    rt: RoundTrip, kind: str
) -> None:
    """R3 lead-4: adding or removing a curve switched the axes off again."""
    name = f"ax_{kind}"
    if kind == "polar":
        rt.app.plot_polar(rt.table, "x", "y", graph_name=name)
    else:
        rt.app.plot_ternary(rt.table, "x", "y", "y2", graph_name=name)
    g = rt.app.graph(name)

    def shown() -> List[Any]:
        axes = (rt.axis(name, a) for a in ("x", "y", "right", "top"))
        return [[a["enabled"], a["show_ticks"]] for a in axes]

    def add_and_remove() -> List[Any]:
        seen = []
        for right in (False, True):
            g.add_curve(rt.table, "y3", "x", right_axis=right)
            seen.append(shown())
        rt.app.call("plot.remove_curve", graph=name, curve=0)
        return seen + [shown()]

    off = [[False, False]] * 4
    assert shown() == off
    assert add_and_remove() == [off] * 3
    for axis in ("x", "y"):
        rt.app.call("graph.set_axis", graph=name, axis=axis, enabled=True)
    chosen = shown()
    assert chosen[:2] == [[True, True]] * 2
    assert add_and_remove() == [chosen] * 3


@pytest.mark.parametrize("kind", ["xy", "color_scatter"])
def test_a_clone_has_the_same_automatic_ticks(rt: RoundTrip, kind: str) -> None:
    """R3 lead-3: ticks 0, 1, 2 ... 9 came back as 0, 2, 4, 6, 8 in a clone."""
    if kind == "xy":
        rt.app.plot_xy(rt.table, "x", "y", graph_name="tk")
    else:
        rt.app.plot_color_scatter(rt.table, "x", "y", "y3", graph_name="tk")

    def ticks(name: str) -> List[Any]:
        return [rt.axis(name, a)["major_ticks"] for a in ("x", "y", "right", "top")]

    assert rt.axis("tk", "y")["major_ticks"] == list(range(10))
    _assert_all(rt.after_each_way("tk", ticks), ticks("tk"))


@pytest.mark.parametrize("case", ["double_y", "color_scatter", "density", "error_bars"])
@pytest.mark.parametrize("scale", [1e6, 1e7, 1e-9])
def test_wide_tick_labels_leave_room_for_the_canvas(rt: RoundTrip, case: str, scale: float) -> None:
    """R4 lead-3: labels like 1.6e+07 left a canvas of a few pixels and an x axis 0..200."""
    make = _SCALE_CASES[case][0]
    axis = make(rt.app, 1.0, 1.0).inspect()["layers"][0]["axes"]["x"]
    rt.app.new_project(force=True)
    info = make(rt.app, 1.0, scale).inspect()
    layer = info["layers"][0]
    width, height = layer["canvas_rect_px"][2:]
    assert width >= 0.3 * info["page"]["width_px"], layer["canvas_rect_px"]
    assert height >= 0.3 * info["page"]["height_px"], layer["canvas_rect_px"]
    if case != "density":  # its x axis is scaled as well
        got = layer["axes"]["x"]
        assert (got["min"], got["max"]) == (axis["min"], axis["max"])


def test_default_fonts_stay_when_the_labels_are_short(rt: RoundTrip) -> None:
    """R4 lead-3: only labels that leave no room get smaller."""
    fonts = []
    for case in ("line", "double_y", "color_scatter"):
        g = _SCALE_CASES[case][0](rt.app, 1.0, 1.0)
        fonts.append(rt.axis(g.name, "y")["numbers_font_pt"])
        rt.app.new_project(force=True)
    assert fonts[0] == fonts[1] == fonts[2]


def test_pole_figure_axes_shown_by_the_user_are_kept(rt: RoundTrip) -> None:
    """R4 lead-6: undo, a clone and open switched the axes and the frame of a pole figure off."""
    data: Dict[str, List[float]] = {"a": [], "b": [], "i": []}
    for alpha in range(0, 91, 15):
        for beta in range(0, 360, 30):
            data["a"].append(alpha)
            data["b"].append(beta)
            data["i"].append(2 + math.cos(math.radians(alpha)) + math.sin(math.radians(beta)))
    t = rt.app.create_table("Pole", data=data)
    name = rt.app.plot_pole_figure(t, "a", "b", "i", graph_name="pole").name

    def shown(graph: str) -> List[bool]:
        return [rt.axis(graph, a)["enabled"] for a in ("x", "y", "top")]

    assert shown(name) == [False] * 3
    _assert_all(rt.after_each_way(name, shown), [False] * 3)
    for axis in ("x", "y"):
        rt.app.call("graph.set_axis", graph=name, axis=axis, enabled=True)
    _assert_all(rt.after_each_way(name, shown), [True, True, False])
    rt.app.graph(name).apply_style_preset("isij_85mm")
    assert shown(name) == [True, True, False]
    # a pole figure made in an existing layer hides the axes of that layer
    rt.app.plot_xy(rt.table, "x", "y", graph_name="was_xy")
    rt.app.call("plot.pole_figure", graph="was_xy", table="Pole", alpha="a", beta="b", intensity="i")
    assert shown("was_xy") == [False] * 3


@pytest.mark.parametrize("page", ["rt", "rt_85mm"])
def test_legend_headroom_survives_a_cell_edit(request: pytest.FixtureRequest, page: str) -> None:
    """R4 lead-2: one edited cell autoscaled Y from 0..16 to 0..10 and the legend covered bars."""
    rt = request.getfixturevalue(page)
    a, b = [9.4, 9, 9.7, 1, 9.5, 9], [4, 8, 9, 9.2, 7, 9.4]
    t = rt.app.create_table("Head", data={"x": [1, 2, 3, 4, 5, 6], "a": a, "b": b})
    name = rt.app.plot_bars(t, "x", ["a", "b"], graph_name="head").name

    def state() -> Any:
        info = rt.app.graph(name).inspect()
        codes = {w["code"] for w in info["warnings"]}
        y = info["layers"][0]["axes"]["y"]
        return [y["min"], y["max"], "LEGEND_OVERLAPS_DATA" in codes]

    fresh = state()
    assert fresh[0] == 0 and fresh[1] > 10 and not fresh[2], fresh  # room for the legend
    t.set_cell(0, "a", 9.3)
    assert state() == fresh
    t.undo()
    assert state() == fresh
    # a wrong value and its correction leave nothing behind
    for wrong in (94, -5, 0.1):
        t.set_cell(0, "a", wrong)
        assert not state()[2], wrong
        t.set_cell(0, "a", 9.4)
        assert state() == fresh, wrong
    # a range the user set stays
    rt.app.call("graph.set_axis", graph=name, axis="y", min=0, max=10)
    t.set_cell(0, "a", 9.2)
    assert state()[:2] == [0, 10]


def _inspected(rt: RoundTrip, graph: str) -> Dict[str, Any]:
    layer: Dict[str, Any] = rt.app.graph(graph).inspect()["layers"][0]
    return layer


def _pie_legend(rt: RoundTrip, graph: str) -> List[str]:
    text = re.sub(r"(\\p\{\d+\}) ", r"\1", _inspected(rt, graph)["legend"]["text"])
    return text.strip().split("\n")


def test_pie_legend_follows_the_data(rt: RoundTrip) -> None:
    """R4-graphcore-1: the slices changed, the percentages and names in the legend did not."""
    t = rt.app.create_table("Pie", data={"cat": ["a", "b", "c", "d"], "v": [10, 20, 70, 0]})
    name = rt.app.plot_pie(t, "v", graph_name="pie").name
    fresh = ["\\p{1}a (10.0%)", "\\p{2}b (20.0%)", "\\p{3}c (70.0%)"]
    assert _pie_legend(rt, name) == fresh
    t.set_cell(1, "v", 120)
    assert _pie_legend(rt, name) == ["\\p{1}a (5.0%)", "\\p{2}b (60.0%)", "\\p{3}c (35.0%)"]
    t.undo()
    assert _pie_legend(rt, name) == fresh
    # slices that go and come, also when all of them are gone for a while
    t.set_cell(0, "v", 0)
    assert _pie_legend(rt, name) == ["\\p{1}b (22.2%)", "\\p{2}c (77.8%)"]
    t.set_cell(3, "v", 10)
    t.set_cell(0, "v", 0.0)
    assert _pie_legend(rt, name) == ["\\p{1}b (20.0%)", "\\p{2}c (70.0%)", "\\p{3}d (10.0%)"]
    t.set_column("v", [0, 0, 0, 0])
    t.set_column("v", [10, 20, 70, 0])
    assert _pie_legend(rt, name) == fresh
    t.set_cell(2, "cat", "Z")
    assert _pie_legend(rt, name)[2] == "\\p{3}Z (70.0%)"
    # what the user wrote stays, only the numbers and the colours follow
    rt.app.graph(name).set_legend(text="Shares\n\\p{1} phase a, 10.0 %\n\\p{2} b\n\\p{3} 70 of 100")
    t.set_cell(1, "v", 120)
    expected = ["Shares", "\\p{1}phase a, 5.0 %", "\\p{2}b", "\\p{3}70 of 100"]
    _assert_all(rt.after_each_way(name, lambda g: _pie_legend(rt, g)), expected)
    # the reopened pie and its copy go on following
    t = rt.app.table("Pie")
    rt.app.clone_window(name, "pie_copy")
    t.set_cell(1, "v", 20)
    t.set_cell(1, "cat", "beta")
    for g in (name, "pie_copy"):
        assert _pie_legend(rt, g) == [
            "Shares", "\\p{1}phase a, 10.0 %", "\\p{2}beta", "\\p{3}70 of 100"
        ]


def test_pie_legend_leaves_out_empty_slices(rt: RoundTrip) -> None:
    """A row with 0 has no slice, but its legend entry took the colour of the next one."""
    t = rt.app.create_table(
        "Zero", data={"cat": ["a", "b", "c"], "v": [0, 25, 75], "other": ["p", "q", "r"]}
    )
    name = rt.app.plot_pie(t, "v").name
    assert _pie_legend(rt, name) == ["\\p{1}b (25.0%)", "\\p{2}c (75.0%)"]
    # the names come from the column that was asked for, also for a slice that comes later
    name = rt.app.call("plot.pie", table="Zero", col="v", label_col="other")["name"]
    t.set_cell(0, "v", 100)
    assert _pie_legend(rt, name) == ["\\p{1}p (50.0%)", "\\p{2}q (12.5%)", "\\p{3}r (37.5%)"]


def test_error_bars_need_a_numeric_column(rt: RoundTrip) -> None:
    """R4-graphcore-5: cells like '±0.5' (a text column) gave bars as long as the row number."""
    t = rt.app.create_table(
        "Err", data={"x": [1, 2, 3], "y": [5, 6, 7], "e": ["±0.5", "±0.4", "±0.3"], "n": [1, 2, 1]}
    )
    for kwargs in ({"y_err_col": "e"}, {"y_err_cols": ["e"]}, {"x_err_col": "e"}):
        with pytest.raises(tg.ToriGraphError, match="'e'"):
            rt.app.call("plot.xy", table="Err", x_col="x", y_cols=["y"], **kwargs)
    g = rt.app.plot_xy(t, "x", ["y"])
    with pytest.raises(tg.ToriGraphError, match="'e'"):
        g.add_error_bars("e")
    assert g.add_error_bars("n")["ok"]


def test_shared_axes_keep_one_range_after_an_edit(rt: RoundTrip) -> None:
    """R4-graphcore-6: with equal ranges nothing tied the panel without numbers to the other."""
    x, y = [1, 2, 3, 4, 5], [1, 3, 5, 7, 9.5]
    rt.app.create_table("SA", data={"x": x, "y": y})
    b = rt.app.create_table("SB", data={"x": x, "y": y[::-1]})
    names = [rt.app.plot_xy(t, "x", ["y"]).name for t in ("SA", "SB")]
    before = rt.axis(names[0], "y")
    merged = rt.app.call(
        "graph.merge_graphs", graphs=names, rows=1, cols=2, hide_inner_axes=True
    )

    def ranges() -> List[Any]:
        layers = rt.app.graph(merged["name"]).inspect()["layers"]
        return [[ly["axes"]["y"][k] for k in ("min", "max", "major_ticks")] for ly in layers]

    assert ranges() == [[before[k] for k in ("min", "max", "major_ticks")]] * 2
    b.set_column("y", [10 * v for v in y])
    assert ranges()[0] == ranges()[1]


def test_pole_figure_prints_a_small_maximum(rt: RoundTrip) -> None:
    """R4-graphcore-7: 'max = 0' beside a colour bar up to 0.45."""
    alpha = [a for a in range(0, 91, 10) for _ in range(0, 360, 30)]
    beta = [b for _ in range(0, 91, 10) for b in range(0, 360, 30)]
    for top, shown in ((0.45, r"0\.45"), (1.4, "1.4"), (12345, "12345")):
        values = [0.05 * top] * len(alpha)
        values[36] = top
        t = rt.app.create_table("Pole", data={"a": alpha, "b": beta, "i": values})
        name = rt.app.plot_pole_figure(t, "a", "b", "i", mrd=False).name
        texts = " ".join(m["text"] for m in _inspected(rt, name)["text_markers"])
        assert re.search(rf"max = ({shown}) ", texts), texts


def test_normalised_curves_ignore_masked_points(rt: RoundTrip) -> None:
    """R4-graphcore-11: a masked outlier left the curve flat at 0.02 of its band."""
    t = rt.app.create_table("Mask", data={"x": list(range(6)), "a": [0, 1, 2, 1, 100, 0]})
    t.mask_rows([4])
    name = rt.app.plot_waterfall(t, "x", ["a"], normalize=True).name

    def top() -> float:
        return round(float(_inspected(rt, name)["curves"][0]["data_bounds"]["y_max"]), 6)

    assert top() == 1
    t.unmask_rows([4])
    assert top() == 1
    assert _inspected(rt, name)["curves"][0]["valid_points"] == 6
    t.set_cell(4, "a", 200)
    t.mask_rows([4])
    assert top() == 1


def test_category_axis_survives_a_cell_edit(rt: RoundTrip) -> None:
    """R4-workflow-5: 0.5..4.5 became 0..5 with minor ticks until the project was reopened."""
    names = ["T4", "T6", "T73", "RRA"]
    t = rt.app.create_table("Cat", data={"cat": names, "h": [140, 192, 168, 188]})
    keys = ("min", "max", "major_ticks", "minor_ticks", "tick_labels", "show_labels")
    for kind in ("vertical_bars", "horizontal_bars", "line_symbol"):
        axis = "y" if kind == "horizontal_bars" else "x"
        name = rt.app.plot_xy(t, "cat", ["h"], style=kind, graph_name=f"cat_{kind}").name

        def state(name: str = name, axis: str = axis) -> List[Any]:
            return [rt.axis(name, axis).get(k) for k in keys]

        fresh = state()
        assert fresh[2] == [1, 2, 3, 4], kind
        t.set_cell(0, "h", 150)
        assert state() == fresh, kind
        t.undo()
        assert state() == fresh, kind
        rt.app.call("graph.set_axis", graph=name, axis=axis, show_labels=False)
        t.set_cell(0, "h", 151)
        assert state()[:3] + state()[5:] == fresh[:3] + [False], kind


@pytest.mark.parametrize("kind", ["vertical_bars", "horizontal_bars", "line_symbol"])
def test_category_names_follow_the_column_after_reopen(rt: RoundTrip, kind: str) -> None:
    """R4 lead-5: the graph showed the new name, the saved graph the old one."""
    t = rt.app.create_table("Names", data={"cat": ["a", "b", "c"], "v": [1, 2, 3]})
    axis = "y" if kind == "horizontal_bars" else "x"
    name = rt.app.plot_xy(t, "cat", ["v"], style=kind, graph_name="names").name

    def labels(graph: str) -> List[str]:
        return [str(s) for s in rt.axis(graph, axis)["tick_labels"] if s]

    t.set_cell(2, "cat", "Z")
    _assert_all(rt.after_each_way(name, labels), ["a", "b", "Z"])
    t = rt.app.table("Names")
    t.set_cell(0, "cat", "A")
    assert labels(name) == ["A", "b", "Z"]
    # a name given by hand stays, the others go on following
    rt.app.graph(name).set_category_labels(axis, ["A", "second", "Z"])
    t.set_cell(2, "cat", "c")
    t.set_cell(1, "cat", "B")
    _assert_all(rt.after_each_way(name, labels), ["A", "second", "c"])
    t = rt.app.table("Names")
    t.resize(rows=4)
    t.set_cell(3, "cat", "d")
    t.set_cell(3, "v", 4)
    _assert_all(rt.after_each_way(name, labels), ["A", "second", "c", "d"])


@pytest.mark.parametrize("cat", [["a", "b", "c"], [1, 2, 3]], ids=["text", "numbers"])
@pytest.mark.parametrize("data", [[10, 20, 15], [-10, 20, 15]], ids=["positive", "signed"])
def test_long_horizontal_bar_is_not_cut_off(rt: RoundTrip, cat: List[Any], data: List[float]) -> None:
    """R4 lead-1: plot_bars(horizontal=True) kept 0..22.8 when a bar became 90 long."""
    t = rt.app.create_table("Long", data={"cat": cat, "v": data})

    def limits(graph: str) -> List[float]:
        a = rt.axis(graph, "x")
        return [round(float(a[k]), 6) for k in ("min", "max")]

    name = rt.app.plot_bars(t, "cat", ["v"], horizontal=True, graph_name="long").name
    first = limits(name)
    t.set_cell(1, "v", 90)
    assert limits(name)[1] > 90
    again = rt.app.plot_bars(t, "cat", ["v"], horizontal=True, graph_name="again").name
    assert limits(name) == limits(again)
    _assert_all(rt.after_each_way(name, limits), limits(again))
    t = rt.app.table("Long")
    t.set_cell(1, "v", 20)
    assert limits(name) == first
    # a range the user set stays
    rt.app.call("graph.set_axis", graph=name, axis="x", min=0, max=25)
    t.set_cell(1, "v", 90)
    assert limits(name) == [0, 25]


def test_axis_break_keeps_its_ticks_after_an_edit(rt: RoundTrip) -> None:
    """R4 lead-1: ticks 2, 4, 10 became 1, 2, 3, 4, 6, 7, ... until the project was reopened."""
    t = rt.app.create_table("Brk", data={"x": [1, 2, 3, 4, 5], "y": [3, 5, 4, 8, 9]})
    g = rt.app.plot_xy(t, "x", ["y"], style="line", graph_name="brk")
    g.set_axis_break("y", start=4.5, end=5.5)

    def ticks(graph: str) -> List[Any]:
        a = rt.axis(graph, "y")
        return [a["min"], a["max"], a["major_ticks"]]

    first = ticks("brk")
    t.set_cell(1, "y", 5.2)
    assert ticks("brk") == first
    t.set_cell(1, "y", 20)
    _assert_all(rt.after_each_way("brk", ticks), ticks("brk"))


def test_text_beside_a_reference_line_cuts_only_its_own_width(rt: RoundTrip, tmp_path: Path) -> None:
    """R4-workflow-6: one letter removed 11 mm of a dashed line."""
    t = rt.app.create_table("Ref", data={"x": [0, 10], "y": [0, 400]})

    def missing(graph: str, **kwargs: Any) -> float:
        g = rt.app.plot_xy(t, "x", ["y"], style="line", graph_name=graph)
        g.set_axis("x", min=0, max=10)
        g.set_axis("y", min=0, max=400)
        g.apply_style_preset("isij_85mm")
        g.set_legend(visible=False)
        g.add_reference_line(200, color="#ff0000", style="solid")
        g.add_text("A", 2, 212, **kwargs)
        f = tmp_path / f"{graph}.svg"
        rt.app.call("graph.export", graph=graph, path=str(f))
        runs = []
        for tag in re.findall(r'<g[^>]*stroke="#ff0000".*?</g>', f.read_text("utf-8"), re.S):
            for d in re.findall(r'(?:points| d)="([^"]*)"', tag):
                xs = [float(v) for v in re.findall(r"(-?[\d.]+),-?[\d.]+", d)]
                if len(xs) >= 2:
                    runs.append((min(xs), max(xs)))
        runs.sort()
        assert runs, graph
        total = max(r[1] for r in runs) - runs[0][0]
        return 100 * sum(max(0.0, b[0] - a[1]) for a, b in zip(runs, runs[1:])) / total

    assert 1 < missing("ref_plain") < 10
    # with a frame or a background the whole box is left out, as before
    assert missing("ref_framed", frame=True) > 15
    assert missing("ref_filled", background_color="#ffffcc") > 15


@pytest.mark.parametrize("pdf", ["normal", "lognormal"])
def test_pdf_over_a_histogram_follows_the_data(rt: RoundTrip, pdf: str) -> None:
    """R4d-1: after an edit the bars showed the new data and the PDF curve the old."""
    t = rt.app.create_table("Pd", data={"v": [1, 2, 2.5, 3, 3, 3.5, 4, 4, 5, 6, 7, 9]})

    def overlay(graph: str) -> Any:
        curve = rt.layer(graph)["curves"][1]
        data = rt.app.table(curve["title"].rsplit("_", 1)[0]).get_data_dict()
        return pytest.approx(data["X"] + data["PDF"], rel=1e-9)

    def fresh() -> List[float]:
        rt.app.call("plot.histogram", table="Pd", col="v", overlay_pdf=pdf, name="hf")
        want = overlay("hf").expected
        rt.app.call("app.close_window", name="hf")
        return want

    rt.app.call("plot.histogram", table="Pd", col="v", overlay_pdf=pdf, name="hp")
    first = fresh()
    assert first == overlay("hp")
    t.set_cell(11, "v", 30)
    seen = overlay("hp")
    rt.app.undo(table="Pd")
    assert first == overlay("hp")
    rt.app.redo(table="Pd")
    edited = fresh()
    assert edited != first
    assert edited == seen
    for way, seen in rt.after_each_way("hp", overlay):
        assert edited == seen, way
    rt.app.table("Pd").set_cell(11, "v", 9)
    assert first == overlay("hp")


@pytest.fixture(scope="module")
def factory_app(torigraph_exe: Path, tmp_path_factory: pytest.TempPathFactory) -> Iterator[tg.Session]:
    """New graphs with the page of a fresh installation, not that of the last graph."""
    with pytest.MonkeyPatch.context() as mp:
        mp.setenv("TORIGRAPH_SETTINGS_INI", str(tmp_path_factory.mktemp("factory") / "settings.ini"))
        with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
            yield app


@pytest.mark.parametrize("preset", [None, "isij_85mm"])
@pytest.mark.parametrize("case", ["numbers", "months", "names", "days", "hours"])
def test_default_axis_labels_do_not_overlap(
    factory_app: tg.Session, tmp_path: Path, case: str, preset: str | None
) -> None:
    """R5-figures-4, R5-figures-5: numbers, names and dates of a new graph overprinted each other."""
    factory_app.new_project(force=True)
    rt = RoundTrip(factory_app, tmp_path)
    y = list(range(1, 13))
    names = ["鋳造まま", "均質化処理", "熱間押出", "人工時効", "過時効", "溶体化"]
    start = dt.datetime(2025, 1, 1)
    x: List[Any] = {
        "numbers": [-20000 + 4000 * i for i in range(11)],
        "months": "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split(),
        "names": names,
        "days": [start + dt.timedelta(days=30 * i) for i in y],
        "hours": [start + dt.timedelta(hours=2 * i) for i in y],
    }[case]
    t = rt.app.create_table("Lab", data={"x": x, "y": y[: len(x)]})
    if case in ("days", "hours"):
        t.set_meta("x", mode="datetime")
    plot = rt.app.plot_bars if case in ("months", "names") else rt.app.plot_xy
    g = plot(t, "x", "y", graph_name="lab")
    if preset:
        g.apply_style_preset(preset)

    def labels(graph: str) -> Tuple[List[str], int]:
        a = rt.axis(graph, "x")
        return [s for s in a["tick_labels"] if s], a["label_rotation"]

    assert "TICK_LABEL_COLLISION" not in [w["code"] for w in g.diagnose_layout()]
    shown, angle = labels("lab")
    assert len(shown) >= 2
    if case in ("months", "names"):
        assert (shown, angle < 0) == (x, True)
    if case == "days":
        assert all(re.fullmatch(r"\d{4}-\d\d-\d\d", s) for s in shown), shown
    if case == "hours":
        assert all(re.fullmatch(r"\d{4}-\d\d-\d\d\s\d\d:\d\d", s) for s in shown), shown
    _assert_all(rt.after_each_way("lab", labels), (shown, angle))


def test_label_angle_of_the_user_stays(rt: RoundTrip) -> None:
    """R5-figures-4: names are turned for room, but not after an angle was asked for."""
    t = rt.app.create_table("Ang", data={"n": [f"Specimen {i}" for i in range(9)], "y": [1] * 9})
    g = rt.app.plot_bars(t, "n", "y", graph_name="ang")
    assert rt.axis("ang", "x")["label_rotation"] < 0
    g.set_axis("x", label_rotation=0)
    # the names that are left out are reported, because a reader cannot guess them
    left_out = [w for w in g.diagnose_layout() if w["code"] == "TICK_LABEL_COLLISION"]
    assert left_out and "not drawn" in left_out[0]["message"]
    _assert_all(rt.after_each_way("ang", lambda n: rt.axis(n, "x")["label_rotation"]), 0)


def test_first_preset_gives_the_same_frame_as_the_second(rt: RoundTrip) -> None:
    """Names turned for a moment while the preset was applied left a smaller frame behind."""
    names = ["As-cast", "Homogenized", "Extruded", "Aged"]
    t = rt.app.create_table("Twice", data={"g": names, "F": [1, 2, 5, 7], "M": [3, 4, 3, 2]})
    g = rt.app.plot_stacked_bars(t, "g", ["F", "M"], graph_name="twice")

    def frame() -> Any:
        layer = g.inspect()["layers"][0]
        return layer["canvas_rect_px"], layer["axes"]["x"]["label_rotation"]

    g.apply_style_preset("isij_85mm")
    first = frame()
    g.apply_style_preset("isij_85mm")
    assert first == frame()


_BIG = {"table": "RT2", "x_col": "x", "y_col": "big"}
#: Commands that change the room the axes, titles and the legend need beside the frame.
_MARGIN_EDITS: Dict[str, List[Tuple[str, Dict[str, Any]]]] = {
    "right axis": [("plot.add_curve", {**_BIG, "right_axis": True, "layer": 0})],
    "hidden y labels": [("graph.set_axis", {"axis": "y", "show_labels": False, "layer": 0})],
    "top labels": [
        ("graph.set_axis", {"axis": "top", "enabled": True, "show_labels": True, "layer": 0})
    ],
    "tick font": [("graph.set_axis", {"axis": "y", "numbers_font_size": 26, "layer": 0})],
    "tick format": [
        ("graph.set_axis", {"axis": "y", "tick_format": "scientific", "precision": 4, "layer": 0})
    ],
    "rotation": [("graph.set_axis", {"axis": "x", "label_rotation": 90, "layer": 0})],
    "title": [("graph.set_title", {"title": "Title", "font_size": 30, "layer": 0})],
    "legend outside": [("graph.set_legend", {"position": "outside_right", "layer": 0})],
    "dropped column": [
        ("graph.drop_columns", {"table": "RT2", "cols": ["big"], "x_col": "x", "layer": 0})
    ],
    "cell": [("table.set_cell", {"row": 4, "col": "y", "value": 4000000})],
    "page size": [("graph.set_page_size", {"width": 120, "height": 80, "unit": "mm"})],
    "preset": [("graph.apply_style_preset", {"preset": "isij_85mm"})],
    "linked layer": [("graph.add_linked_layer", {"parent_layer": 0})],
    "redo": [
        ("plot.add_curve", {**_BIG, "right_axis": True, "layer": 0}),
        ("app.undo", {}),
        ("app.redo", {}),
    ],
}


@pytest.mark.parametrize("page", ["rt", "rt_85mm"])
@pytest.mark.parametrize("kind", ["locked", "ratio 1.5", "free", "by hand"])
def test_frames_are_the_saved_ones_after_every_edit(
    request: pytest.FixtureRequest, page: str, kind: str
) -> None:
    """R5d-1: a locked frame was 448 x 516 after some edits, and 446 x 446 when opened again."""
    rt: RoundTrip = request.getfixturevalue(page)
    app = rt.app
    data = {"x": list(range(8)), "y": [1, 5, 3, 7, 2, 8, 4, 6]}
    big = [100000, 2000000, 500000, 400000, 6000, 300, 7000, 3500000]
    app.create_table("RT2", data={**data, "big": big})

    def frames(graph: str) -> List[List[int]]:
        layers = app.call("graph.inspect", graph=graph, include_ticks=False)["layers"]
        return [layer["canvas_rect_px"] for layer in layers]

    def ranges() -> List[List[float]]:
        axes = [rt.axis(f"fr{n}", "y") for n in range(len(_MARGIN_EDITS))]
        return [[axis["min"], axis["max"]] for axis in axes]

    shown = {}
    for n, (what, commands) in enumerate(_MARGIN_EDITS.items()):
        graph, table = f"fr{n}", f"Fr{n}"
        app.create_table(table, data=data)
        app.call("plot.xy", table=table, x_col="x", y_cols=["y"], name=graph)
        if kind == "by hand":
            app.call(
                "graph.add_layer", graph=graph, x=20, y=30, width=240, height=250, arrange=False
            )
        elif kind != "locked":
            keep = kind != "free"
            app.call("graph.set_aspect_ratio", graph=graph, ratio=1.5, keep=keep)
        placed = frames(graph)[1:]
        for method, params in commands:
            target = {"table": table} if method == "table.set_cell" else {"graph": graph}
            app.call(method, **({} if method.startswith("app.") else target), **params)
        shown[what] = frames(graph)
        width, height = shown[what][0][2:]
        if kind != "free":
            ratio = 1.5 if kind == "ratio 1.5" and what != "preset" else 1.0
            assert abs(width - ratio * height) <= 1.5, (what, width, height)
        if what not in ("page size", "preset"):
            assert shown[what][1 : 1 + len(placed)] == placed, what
    for n, what in enumerate(_MARGIN_EDITS):
        app.clone_window(f"fr{n}", "copy")
        assert frames("copy") == shown[what], what
        app.call("app.close_window", name="copy")
    drawn = ranges()
    app.save_project(str(rt.path))
    app.open_project(str(rt.path), force=True)
    assert {what: frames(f"fr{n}") for n, what in enumerate(_MARGIN_EDITS)} == shown
    assert ranges() == drawn


@pytest.mark.parametrize("page", ["rt", "rt_85mm"])
def test_a_project_without_saved_frames_opens_as_before(
    request: pytest.FixtureRequest, page: str
) -> None:
    """Projects of earlier versions do not hold the frames (<ToriLayerFrames>)."""
    rt: RoundTrip = request.getfixturevalue(page)
    rt.app.plot_xy(rt.table, "x", "y", graph_name="g")
    rt.app.call("graph.set_axis", graph="g", axis="y", title="a longer title", title_font_size=20)

    def frame() -> List[int]:
        return rt.app.call("graph.inspect", graph="g")["layers"][0]["canvas_rect_px"]

    drawn = frame()
    rt.app.save_project(str(rt.path))
    lines = rt.path.read_text(encoding="utf-8").splitlines(keepends=True)
    old = [line for line in lines if not line.startswith("<ToriLayerFrames")]
    assert len(old) == len(lines) - 1
    rt.path.write_text("".join(old), encoding="utf-8")
    rt.app.open_project(str(rt.path), force=True)
    assert frame() == drawn


@pytest.mark.parametrize("page", ["rt", "rt_85mm"])
def test_undo_after_a_table_edit_leaves_room_for_the_labels(
    request: pytest.FixtureRequest, page: str
) -> None:
    """The frame of the undo step is taken only if the labels of the data of now fit beside it."""
    rt: RoundTrip = request.getfixturevalue(page)
    rt.app.plot_xy(rt.table, "x", "y", graph_name="g")
    rt.app.call("graph.set_title", graph="g", title="title")
    rt.table.set_cell(4, "y", 4000000)

    def layer() -> Dict[str, Any]:
        return rt.app.call("graph.inspect", graph="g")["layers"][0]

    rt.app.undo(graph="g")
    x, y, width, height = layer()["canvas_rect_px"]
    assert abs(width - height) <= 1
    assert min(layer()["layer_rect_px"][:2]) >= 0


def test_a_new_graph_does_not_lock_the_one_before(rt: RoundTrip) -> None:
    """The menu check mark of the new graph's lock was applied to the graph active until then."""
    app = rt.app
    app.plot_xy(rt.table, "x", "y", graph_name="first")
    app.call("graph.set_aspect_ratio", graph="first", ratio=1.3, keep=False)
    app.call("graph.drop_columns", graph="first", table="RT", cols=["y3"], x_col="x")
    app.plot_xy(rt.table, "x", "y", graph_name="second")
    locks = [app.call("graph.get_info", graph=g)["keep_aspect_ratio"] for g in ("first", "second")]
    assert locks == [False, True]


LONG_NAMES = ["alpha one", "beta two", "gamma three", "delta four", "epsilon five"]


def _as_older_version(path: Path, *strip: Tuple[str, str]) -> None:
    """Take out of a saved project what version 1.1.0 did not write yet."""
    raw = path.read_bytes()
    text = (gzip.decompress(raw) if raw[:2] == b"\x1f\x8b" else raw).decode("utf-8")
    for pattern, new in strip:
        text, count = re.subn(pattern, new, text)
        assert count, pattern
    path.write_bytes(text.encode("utf-8"))


def _picture(rt: RoundTrip, graph: str) -> bytes:
    f = rt.path.with_name(f"{graph}.png")
    rt.app.call("graph.export", graph=graph, path=str(f), dpi=70)
    return f.read_bytes()


@pytest.mark.parametrize("way", ["session", "clone", "undo", "reopen", "old file"])
def test_longer_names_are_turned_after_undo_and_open(rt: RoundTrip, way: str) -> None:
    """R6-diffgraph-2: undo and open took the angle 0 for one of the user."""
    t = rt.app.create_table("Nm", data={"c": list("abcde"), "y": [1, 2, 3, 4, 5]})
    g = rt.app.plot_bars(t, "c", "y", graph_name="nm")
    name = "nm"
    if way == "clone":
        rt.app.clone_window("nm", "nm2")
        name = "nm2"
    elif way == "undo":
        g.set_title("later edit")
        g.undo()
    elif way in ("reopen", "old file"):
        rt.app.save_project(str(rt.path))
        if way == "old file":
            _as_older_version(rt.path, (r"<ToriLabelAngles [^>]*/>\r?\n", ""))
        rt.app.open_project(str(rt.path), force=True)
    assert rt.axis(name, "x")["label_rotation"] == 0
    rt.app.table("Nm").set_column("c", LONG_NAMES)
    a = rt.axis(name, "x")
    if way == "old file":  # whose angle it is, is not known: it stays
        assert a["label_rotation"] == 0
        rt.app.graph(name).apply_style_preset("isij_85mm")
        a = rt.axis(name, "x")
    assert (a["tick_labels"], a["label_rotation"] < 0) == (LONG_NAMES, True)


@pytest.mark.parametrize("preset", ["isij_85mm", "lab_slide_83mm", "slide_28pt"])
def test_presets_keep_the_label_angle_of_the_user(rt: RoundTrip, preset: str) -> None:
    """R6-diffgraph-3: only an angle other than 0 was kept; also after undo and open."""
    t = rt.app.create_table("Nm", data={"c": LONG_NAMES, "y": [1, 2, 3, 4, 5]})
    rt.app.plot_bars(t, "c", "y", graph_name="nm").set_axis("x", label_rotation=0)

    def angle(graph: str) -> float:
        rt.app.graph(graph).apply_style_preset(preset)
        return rt.axis(graph, "x")["label_rotation"]

    _assert_all(rt.after_each_way("nm", angle), 0)


@pytest.mark.parametrize(
    "lo, hi",
    [(101290, 101350), (16080000, 16107165), (4.6e-6, 4.6006e-6), (0, 5e5), (1e-12, 1.0035e-12)],
)
def test_tick_labels_give_the_value_of_the_tick(rt: RoundTrip, lo: float, hi: float) -> None:
    """R6-numbers-1: a label that was unlike its neighbours was taken for right (1.014e+05)."""
    g = rt.app.plot_xy(rt.table, "x", "y", graph_name="tv")
    g.set_axis("y", lim=(lo, hi))
    a = rt.axis("tv", "y")
    ticks = a["major_ticks"]
    step = min(abs(q - p) for p, q in zip(ticks, ticks[1:]))
    assert any(a["tick_labels"])
    for tick, text in zip(ticks, a["tick_labels"]):
        assert not text or abs(float(text) - tick) <= 0.05 * step, (tick, text)


def test_many_names_do_not_freeze(rt: RoundTrip) -> None:
    """R6-bigdata-1: each layout measured every combination of the names (35 s for 1000)."""
    n = 1000
    rt.app.create_table("Big", data={"c": [f"run {i} a" for i in range(n)], "y": list(range(n))})
    start = time.monotonic()
    g = rt.app.plot_xy("Big", "c", "y", style="line", graph_name="big")
    rt.app.table("Big").set_cell(3, "y", 2.0)
    g.apply_style_preset("isij_85mm")
    # about 1 s; the limit only has to tell it from the 46 s on a slow or busy computer
    assert time.monotonic() - start < 20


@pytest.mark.parametrize("bars, first", [("x", "bars"), ("x", "band"), ("y", "bars")])
def test_error_band_and_bars_of_one_column(rt: RoundTrip, bars: str, first: str) -> None:
    """R6-oldfiles-1: the band was found by the name of its column, so the bars became the band."""
    rt.app.table("RT").add_column("e")
    rt.app.table("RT").set_column("e", [0.5, 0.4, 0.6, 0.3, 0.5, 0.7, 0.2, 0.4])
    rt.app.plot_xy(rt.table, "x", "y", style="scatter", graph_name="eb")
    calls = {
        "bars": ("plot.add_error_bars", {"table": "RT", "err_col": "e", "direction": bars}),
        "band": ("graph.add_error_band", {"table": "RT", "err": "e"}),
    }
    for what in (first, "band" if first == "bars" else "bars"):
        rt.app.call(calls[what][0], graph="eb", curve=0, **calls[what][1])
    before = _picture(rt, "eb")
    for way, now in rt.after_each_way("eb", lambda n: _picture(rt, n)):
        assert now == before, way
    if bars == "x":  # the band is the vertical one, which an older file tells as well
        _as_older_version(rt.path, (r"(<ToriErrorBand[^>]*?) idx=\"\d+\" n=\"\d+\"", r"\1"))
        rt.app.open_project(str(rt.path), force=True)
        assert _picture(rt, "eb") == before


def test_moved_polar_series_keep_their_data(rt: RoundTrip) -> None:
    """R6 lead-2: a moved polar curve was drawn with the data of the other one after opening."""
    rt.app.call("plot.polar", table="RT", theta_col="x", r_cols=["y", "y2"], graph_name="pm")
    rt.app.call("graph.move_curve", graph="pm", curve=0, direction="top")

    def curves(graph: str) -> List[Any]:
        layer = rt.app.call("graph.inspect", graph=graph)["layers"][0]
        return [
            (c["color"], [round(v, 6) for v in c["data_bounds"].values()]) for c in layer["curves"]
        ]

    before = curves("pm")
    assert before[0][1] != before[1][1]
    _assert_all(rt.after_each_way("pm", curves), before)


@pytest.mark.parametrize("scale", ["linear", "log10"])
def test_ticks_beside_a_break_follow_the_font_at_once(rt: RoundTrip, scale: str) -> None:
    """R6 lead-1: smaller numbers gave more ticks, but only after the project was opened again."""
    y = [math.cos(i / 4) * 50 + 100 for i in range(40)]
    t = rt.app.create_table("Bk", data={"x": list(range(40)), "y": y})
    g = rt.app.plot_xy(t, "x", "y", graph_name="bk")
    g.set_axis("y", scale=scale)
    g.set_axis_break("y", start=70, end=90)
    for preset in ("slide_28pt", "isij_85mm"):
        g.apply_style_preset(preset)
        ticks = rt.axis("bk", "y")["major_ticks"]
        _assert_all(rt.after_each_way("bk", lambda n: rt.axis(n, "y")["major_ticks"]), ticks)
        g = rt.app.graph("bk")


@pytest.mark.parametrize("axis, style", [("x", "vertical_bars"), ("y", "horizontal_bars")])
def test_break_of_a_category_axis_stays(rt: RoundTrip, axis: str, style: str) -> None:
    """R6 lead-2: only the break marks were left, and the bars beside them were cut off."""
    names_in = [f"n{i}" for i in range(1, 7)]
    t = rt.app.create_table("Cb", data={"c": names_in, "y": [3, 5, 4, 8, 6, 7]})
    g = rt.app.plot_xy(t, "c", "y", style=style, graph_name="cb")
    g.set_axis_break(axis, start=2.2, end=3.8)

    def names(graph: str) -> List[str]:
        return rt.axis(graph, axis)["tick_labels"]

    assert names("cb") == ["n1", "n2", "n4", "n5", "n6"]
    before = _picture(rt, "cb")
    for way, now in rt.after_each_way("cb", lambda n: (names(n), _picture(rt, n))):
        assert now == (["n1", "n2", "n4", "n5", "n6"], before), way
    rt.app.table("Cb").set_cell(0, "y", 3.5)
    assert names("cb") == ["n1", "n2", "n4", "n5", "n6"]
    rt.app.graph("cb").apply_style_preset("isij_85mm")
    _assert_all(rt.after_each_way("cb", names), ["n1", "n2", "n4", "n5", "n6"])
    rt.app.graph("cb").set_axis(axis, lim=(0.5, 9.5))
    _assert_all(rt.after_each_way("cb", names), ["n1", "n2", "n4", "n5", "n6"])


@pytest.mark.parametrize("what", ["log10", "break"])
@pytest.mark.parametrize("kind", ["double_y", "color_scatter"])
def test_left_axis_does_not_change_the_right_one(rt: RoundTrip, kind: str, what: str) -> None:
    """R6 lead-2: a clone gave the right curve the break of the left axis, and the colour bar
    was logarithmic after opening."""
    if kind == "double_y":
        g = rt.app.plot_double_y(rt.table, "x", "y", "y", graph_name="lr")
    else:
        g = rt.app.plot_color_scatter(rt.table, "x", "y", "y2", graph_name="lr")
    if what == "break":
        g.set_axis_break("y", start=4.2, end=5.8)
    else:
        g.set_axis("y", scale="log10")
    before = _picture(rt, "lr")
    for way, now in rt.after_each_way("lr", lambda n: _picture(rt, n)):
        assert now == before, way


def test_older_polar_graph_with_a_table_curve(rt: RoundTrip) -> None:
    """R6-oldfiles-2: version 1.1.0 did not save the place of a series; the table curve came
    first and stood under the legend entry of the series."""
    rt.app.call("plot.polar", table="RT", theta_col="x", r_cols=["y"], graph_name="po")
    rt.app.call(
        "plot.add_curve", graph="po", table="RT", x_col="x", y_col="y2", style="line_symbol"
    )

    def state() -> Any:
        curves = rt.app.call("graph.inspect", graph="po")["layers"][0]["curves"]
        info = rt.app.call("graph.get_info", graph="po")["layers"][0]
        bounds = [[round(v, 6) for v in c["data_bounds"].values()] for c in curves]
        return [(c["title"], c["color"]) for c in curves], bounds, info["legend_text"]

    before = state()
    rt.app.save_project(str(rt.path))
    _as_older_version(rt.path, (r'(<ToriPolarSeries[^>]*?) idx="\d+"', r"\1"))
    rt.app.open_project(str(rt.path), force=True)
    assert state() == before


def _places(app: tg.Session, graph: str) -> List[Any]:
    layers = app.call("graph.inspect", graph=graph, include_ticks=False)["layers"]
    return [(layer["layer_rect_px"], layer["canvas_rect_px"]) for layer in layers]


def _panel_by_hand(rt: RoundTrip, overlay: bool = False) -> tg.GraphProxy:
    """The left panel of a 1 x 2 figure, with a right one that was placed by hand."""
    g = rt.app.plot_xy(rt.table, "x", "y", xlabel="Time (s)", ylabel="Load (kN)", graph_name="ph")
    g.add_layer()
    g.arrange_layers(1, 2)
    g.remove_layer(1)
    size = rt.app.call("graph.inspect", graph="ph")["page"]["width_px"]
    x, y, w, h = [int(v * size / 640) for v in (330, 60, 290, 300)]
    g.add_layer(x=x, y=y, width=w, height=h, arrange=False)
    g.add_curve(rt.table, "y3", x_col="x", layer=1)
    if overlay:
        rt.app.call("graph.add_linked_layer", graph="ph", parent_layer=0)
        g.add_curve(rt.table, "y3", x_col="x", layer=2, right_axis=True)
    return g


@pytest.mark.parametrize("page", ["rt", "rt_85mm"])
@pytest.mark.parametrize("overlay", [False, True])
def test_layer_placed_by_hand_gets_its_place_back(
    request: pytest.FixtureRequest, page: str, overlay: bool
) -> None:
    """R7-regrdraw-1: a value of 150000 made the panel small, and it stayed small for good."""
    rt: RoundTrip = request.getfixturevalue(page)
    app, g = rt.app, _panel_by_hand(rt, overlay)
    app.table("RT").set_cell(0, "y3", 11)  # an edit after the last one of the graph
    start = _places(app, "ph")

    def cell(value: float) -> None:
        app.table("RT").set_cell(4, "y", value)

    for value in (12000, 150000, 2500000, 150000):
        cell(value)
        assert _places(app, "ph")[0] != start[0]
        cell(2)
        assert _places(app, "ph") == start, value
        cell(value)
        app.call("app.undo")
        assert _places(app, "ph") == start, ("undo", value)

    g.set_title("Two\nlines", font_size=20, layer=0)
    assert _places(app, "ph")[1] == start[1]
    g.set_title("", font_size=20, layer=0)
    assert _places(app, "ph") == start

    # the graph is changed, exported and undone while the labels are long
    cell(150000)
    small = _places(app, "ph")
    _picture(rt, "ph")
    assert _places(app, "ph") == small
    g.set_title("Two\nlines", font_size=20, layer=0)
    app.undo(graph="ph")
    assert _places(app, "ph") == small
    cell(2)
    assert _places(app, "ph") == start

    # so is the project saved and the graph copied
    cell(150000)
    app.clone_window("ph", "copy")
    assert _places(app, "copy") == small
    app.save_project(str(rt.path))
    app.open_project(str(rt.path), force=True)
    app.open_project(str(rt.path))  # refused if opening had modified the project
    assert _places(app, "ph") == small
    cell(2)
    assert _places(app, "ph") == _places(app, "copy") == start


_LOCKS: Dict[str, Callable[[tg.GraphProxy], Any]] = {
    "square": lambda g: None,
    "free": lambda g: g.set_aspect_ratio(False),
    "ratio 1.5": lambda g: g.set_aspect_ratio(True, 1.5),
    "fixed size": lambda g: g.set_page_size(200, 170, frame_width=100, frame_height=80),
    "journal": lambda g: g.apply_style_preset("isij_85mm"),
}


@pytest.mark.parametrize("lock", _LOCKS)
def test_linked_layer_stays_on_the_frame_of_its_parent(rt: RoundTrip, lock: str) -> None:
    """R7-regrdraw-2: a tick font, a title or the right axis of the linked layer moved its frame,
    and a point at x = 30 was drawn at 27 of the axis below it."""
    g = rt.app.plot_xy(rt.table, "x", "y", xlabel="Time (s)", ylabel="Load", graph_name="lk")
    g.add_linked_layer()
    g.add_curve(rt.table, "y3", x_col="x", layer=1, right_axis=True)
    _LOCKS[lock](g)
    g.set_axis("right", layer=1, title="Temperature (K)", tick_font_size=20)
    g.set_axis("y", layer=0, tick_font_size=20)
    start = _places(rt.app, "lk")
    edits = {
        "right font": lambda on: g.set_axis("right", layer=1, tick_font_size=26 if on else 20),
        "left font": lambda on: g.set_axis("y", layer=0, tick_font_size=30 if on else 20),
        "title": lambda on: g.set_title("Two\nlines" if on else "", font_size=20, layer=1),
        "labels": lambda on: g.set_axis("right", layer=1, show_labels=not on),
        "top labels": lambda on: g.set_axis("top", layer=1, show_labels=not on),
        "cell": lambda on: rt.app.table("RT").set_cell(2, "y3", 150000 if on else 50),
    }
    for what, edit in edits.items():
        for on in (True, False):
            edit(on)
            (_, parent), (_, child) = _places(rt.app, "lk")
            assert child == parent, (what, on)
        assert _places(rt.app, "lk") == start, what


def test_page_size_leaves_the_final_layout(rt: RoundTrip, tmp_path: Path) -> None:
    """R7-regrdraw-3: with a fixed value axis the names were turned only by the first export,
    which made the frame smaller and the saved project modified."""
    app = rt.app
    app.create_table("Cn", data={"c": LONG_NAMES, "y": [1, 2, 3, 4, 55], "y2": [2, 3, 4, 3, 2]})
    app.save_project(str(tmp_path / "table.sciprj"))

    def stacked() -> tg.GraphProxy:
        return app.plot_stacked_bars("Cn", "c", ["y", "y2"], graph_name="g")

    def fixed_axis() -> tg.GraphProxy:
        g = app.plot_bars("Cn", "c", ["y"], horizontal=False, graph_name="g")
        g.set_axis("y", min=0, max=80)
        return g

    def state() -> Any:
        layer = app.call("graph.inspect", graph="g")["layers"][0]
        angle = layer["axes"]["x"]["label_rotation"]
        return layer["layer_rect_px"], layer["canvas_rect_px"], angle

    seen = set()
    for plot in (stacked, fixed_axis):
        for width in (60, 90, 140, 200, 320):
            for frame in ({}, {"frame_width": 40, "frame_height": 30}):
                g = plot()
                g.set_page_size(width, 0.8 * width, **frame)
                shown = state()
                seen.add(shown[2])
                app.save_project(str(rt.path))
                g.export(tmp_path / "x.png", dpi=70)
                assert state() == shown, (plot.__name__, width, frame)
                # refused if the export had modified the project
                app.open_project(str(tmp_path / "table.sciprj"))
    assert seen >= {-35, -90}


def test_auto_layout_keeps_a_range_that_zooms_in(rt: RoundTrip) -> None:
    """R7-docsreader-2: auto_layout before the export showed all of the data again."""

    def ranges(g: tg.GraphProxy) -> List[Tuple[float, float]]:
        return [(rt.axis(g.name, a)["min"], rt.axis(g.name, a)["max"]) for a in ("x", "y")]

    g = rt.app.plot_xy(rt.table, "x", "y", graph_name="zi")
    g.apply_style_preset("isij_85mm")
    g.set_axis("x", lim=(0, 4), step=1)
    g.set_axis("y", lim=(0, 4), step=1)
    g.auto_layout()
    assert ranges(g) == [(0, 4), (0, 4)]
    assert "CURVE_CLIPPED_BY_AXIS" in {w["code"] for w in g.diagnose_layout()}
    # a range without any data is still a mistake
    g.set_axis("y", lim=(600, 800))
    g.auto_layout()
    (x_range, (low, high)) = ranges(g)
    assert x_range == (0, 4) and low <= 1 and high >= 8


def test_auto_layout_adds_no_room_to_a_range_you_set(rt: RoundTrip) -> None:
    """R8-regrlayout-3: the documentation said that room for the legend may be added to it."""
    x = [i / 40 for i in range(401)]
    waves = {f"y{k}": [5 + 4.99 * math.sin(7 * v + 1.6 * k) for v in x] for k in range(4)}
    rt.app.create_table("Full", data={"x": x, **waves})
    top = {}
    for fixed in (False, True):
        g = rt.app.plot_xy("Full", "x", list(waves), graph_name=f"full{fixed}")
        if fixed:
            g.set_axis("y", min=0, max=10)
        g.auto_layout(allow_outside_legend=False)
        top[fixed] = rt.axis(g.name, "y")["max"]
    assert top[True] == 10 < top[False]
    docs = [
        next(m for m in rt.app.describe_api()["methods"] if m["method"] == "graph.auto_layout"),
        tg.GraphProxy.auto_layout.__doc__,
    ]
    for text in docs:
        assert "may be added" not in str(text)
        assert "no room" in " ".join(str(text).split())


@pytest.mark.parametrize("page", [None, (180, 90)])
def test_page_with_a_linked_top_axis_reopens_the_same(rt: RoundTrip, page: Any) -> None:
    """R8-regrlayout-2: 176 x 176 px panels were 169 x 176 px after opening the project."""
    app = rt.app
    x = list(range(31))
    app.create_table("Top", data={"x": x, "a": x, "b": [v * v for v in x]})
    g = app.plot_xy("Top", "x", "a", graph_name="top")
    g.add_layer()
    g.add_curve("Top", "b", x_col="x", layer=1)
    g.arrange_layers(1, 2)
    app.call("graph.add_linked_layer", graph="top", link_x=True, right_y=False, parent_layer=1)
    g.add_curve("Top", "a", x_col="x", layer=2)
    if page:
        g.set_page_size(*page)
    g.set_axis("top", layer=0, enabled=True, show_labels=True)
    frames = [frame for _, frame in _places(app, "top")]
    app.save_project(str(rt.path))
    app.open_project(str(rt.path), force=True)
    assert [frame for _, frame in _places(app, "top")] == frames


def test_own_scale_of_an_axis_without_curves_is_kept(rt: RoundTrip) -> None:
    """R9-inspector-3: right 273.15 to 323.15 was a copy of the left axis after opening."""

    def scale(axis: str) -> Callable[[str], Tuple[Any, ...]]:
        def read(name: str) -> Tuple[Any, ...]:
            a = rt.layer(name)["axes"][axis]
            return a["min"], a["max"], a["scale"], a["inverted"]

        return read

    own = {"min": 273.15, "max": 323.15}
    cases = [
        ("right", own, (273.15, 323.15, "linear", False)),
        ("top", own, (273.15, 323.15, "linear", False)),
        ("right", {"min": 1, "max": 100, "scale": "log10"}, (1, 100, "log10", False)),
        ("right", {**own, "inverted": True}, (273.15, 323.15, "linear", True)),
    ]
    for i, (axis, chosen, expected) in enumerate(cases):
        g = rt.app.plot_xy(rt.table, "x", "y", graph_name=f"own{i}")
        g.set_axis(axis, show_labels=True, title="T (K)", **chosen)
        _assert_all(rt.after_each_way(g.name, scale(axis)), expected)
        g = rt.app.graph(g.name)
        g.set_axis("x", min=0, max=8)
        g.set_axis("y", min=0, max=9)
        assert scale(axis)(g.name) == expected
        rt.app.undo(graph=g.name)
        rt.app.redo(graph=g.name)
        assert scale(axis)(g.name) == expected

    # an axis that was only switched on goes on showing the scale of the opposite axis
    g = rt.app.plot_xy(rt.table, "x", "y", graph_name="mirror")
    g.set_axis("right", show_labels=True)
    g.set_axis("y", min=0, max=9)
    _assert_all(rt.after_each_way("mirror", scale("right")), (0, 9, "linear", False))


@pytest.mark.parametrize("style", ["vertical_bars", "horizontal_bars"])
def test_smaller_gap_of_grouped_bars_gives_wider_bars(rt: RoundTrip, style: str) -> None:
    """R9-inspector-11: a gap of 43 % was stored as 71 %, so the bars became narrower."""
    app = rt.app

    def gaps(name: str) -> List[int]:
        return [c["bar_gap"] for c in rt.layer(name)["curves"]]

    app.plot_xy(rt.table, "x", ["y", "y2"], style=style, graph_name="gb")
    start = gaps("gb")
    stored = []
    for gap in (93, 80, 63, 57, 43, 20, 0):
        for curve in (0, 1):
            app.call("graph.set_curve_style", graph="gb", curve=curve, bar_gap=gap)
        stored.append(gaps("gb"))
    # two bars side by side touch at 56 %
    assert stored == [[g, g] for g in (93, 80, 63, 57, 56, 56, 56)], start
    _assert_all(rt.after_each_way("gb", gaps), [56, 56])

    new = {}
    for gap in (0, 25, 60):
        app.plot_xy(rt.table, "x", ["y", "y2"], style=style, bar_gap=gap, graph_name=f"gn{gap}")
        new[gap] = gaps(f"gn{gap}")[0]
    assert new[0] < new[25] < new[60]


@pytest.mark.parametrize("n", [3, 5])
def test_middle_bar_is_as_wide_as_the_others(rt: RoundTrip, n: int) -> None:
    """R10-regr9-2: the middle bar of an odd group took any gap and covered its neighbours."""
    app = rt.app
    data = {"x": [1, 2, 3], **{f"y{i}": [i + 1, 3, 2] for i in range(n)}}
    table = app.create_table(name="Bars", data=data)

    def gaps(name: str) -> List[int]:
        return [c["bar_gap"] for c in rt.layer(name)["curves"]]

    app.plot_xy(table, "x", list(data)[1:], style="vertical_bars", graph_name="gb")
    touching = {3: 71, 5: 82}[n]
    for gap in (90, 60, 0):
        for curve in range(n):
            app.call("graph.set_curve_style", graph="gb", curve=curve, bar_gap=gap)
        assert gaps("gb") == [max(gap, touching)] * n
    _assert_all(rt.after_each_way("gb", gaps), [touching] * n)


def _tick_texts(graph: Any, path: Path, wanted: List[str]) -> List[str]:
    """The numbers in the exported figure that are in ``wanted`` or repeat each other."""
    graph.export(str(path))
    texts = re.findall(r"<text[^>]*>([^<]*)</text>", path.read_text(encoding="utf-8"))
    return [t.strip() for t in texts if t.strip() in wanted]


@pytest.mark.parametrize(
    "tick_format, expected",
    [
        ("auto", ["1.5", "2", "2.5", "3", "3.5", "4", "4.5"]),
        ("f", ["1.5", "2.0", "2.5", "3.0", "3.5", "4.0", "4.5"]),
        ("e", [f"{m}e+00" for m in ("1.5", "2.0", "2.5", "3.0", "3.5", "4.0", "4.5")]),
    ],
)
def test_tick_format_of_a_log_axis_tells_the_ticks_apart(
    rt: RoundTrip, tmp_path: Path, tick_format: str, expected: List[str]
) -> None:
    """R10-scales-2: without a precision the numbers were 2 2 3 3 4 4 5."""
    g = rt.app.plot_xy(x=[0, 50, 100], y=[1.2, 2, 4.4], graph_name="gl")
    g.set_axis("y", scale="log10", min=1.045, max=4.83)
    g.set_axis("y", tick_format=tick_format)
    g.set_axis("x", tick_format="f", precision=3)  # its numbers are none of the expected ones
    assert sorted(_tick_texts(g, tmp_path / "log.svg", expected)) == expected


def test_tick_format_stays_when_the_range_changes(rt: RoundTrip) -> None:
    """R10-scales-6: a new range put 'auto' of a log axis back to powers of ten, and the reverse."""

    def fmt(name: str) -> List[Tuple[str, str]]:
        script = rt.app.graph(name).to_python_script(standalone=False)
        lines = [line for line in script.splitlines() if re.search(r"set_axis\(['\"]y['\"]", line)]
        assert lines, script
        return re.findall(r"tick_format=['\"](\w+)['\"], precision=(\d+)", "\n".join(lines))

    for i, (scale, chosen) in enumerate((("log10", "auto"), ("linear", "superscript"))):
        g = rt.app.plot_xy(rt.table, "x", "y", graph_name=f"gf{i}")
        g.set_axis("y", scale=scale, min=1, max=10)
        g.set_axis("y", tick_format=chosen, precision=3)
        before = [(chosen, "3")]
        assert fmt(g.name) == before
        g.set_axis("y", min=1, max=20)
        assert fmt(g.name) == before

        def after_new_range(name: str) -> List[Tuple[str, str]]:
            rt.app.call("graph.set_axis", graph=name, axis="y", min=1, max=30)
            return fmt(name)

        _assert_all(rt.after_each_way(g.name, after_new_range), before)


def test_pie_keeps_what_is_shown(rt: RoundTrip) -> None:
    """R9-inspector-9: the outline that was switched off and the axes that were switched on."""
    app = rt.app
    app.plot_pie(rt.table, "y", graph_name="pie")
    app.call("graph.set_curve_style", graph="pie", curve=0, line_style="none")

    def pen(name: str) -> int:
        return rt.layer(name)["curves"][0]["line_style"]

    _assert_all(rt.after_each_way("pie", pen), 0)
    for wish in ({"enabled": True}, {"show_labels": True}, {"show_ticks": True}):
        with pytest.raises(tg.RpcError, match="pie"):
            app.call("graph.set_axis", graph="pie", axis="x", **wish)
    assert rt.layer("pie")["axes"]["x"]["enabled"] is False
    app.call("graph.set_axis", graph="pie", axis="x", enabled=False)

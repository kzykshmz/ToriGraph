"""Live regressions for axis titles, frames and labels found in the independent review (round 5)."""

from __future__ import annotations

from pathlib import Path
from typing import Any, Callable, Dict, Iterator, List, Tuple

import pytest

import torigraph as tg


@pytest.fixture()
def app(tg_app: tg.Session) -> Iterator[tg.Session]:
    tg_app.new_project(force=True)
    yield tg_app
    tg_app.new_project(force=True)


def _table(app: tg.Session) -> None:
    app.create_table(
        name="T",
        data={"x": [1, 2, 3, 4, 5], "y": [1, 4, 2, 5, 3], "z": [2, 3, 5, 4, 6], "w": [1, 1, 2, 3, 5]},
    )


def _layer(g: tg.GraphProxy) -> Dict[str, Any]:
    return g.info()["layers"][0]


def _title(g: tg.GraphProxy, axis: str) -> str:
    return _layer(g)["axes"][axis]["title"]


def _reopen(app: tg.Session, g: tg.GraphProxy, path: Path) -> tg.GraphProxy:
    app.save_project(str(path))
    app.open_project(str(path), force=True)
    return app.graph(g.name)


# -- R5-diffgui-1 -------------------------------------------------------------------------------


@pytest.mark.parametrize("title", ["Stress\nτ<sub>c</sub> / MPa", "τ<sub>c</sub>\nStress / MPa"])
def test_title_with_markup_keeps_its_line_break(
    app: tg.Session, tmp_path: Path, title: str
) -> None:
    """R5-diffgui-1: only the first line was looked at to find out whether a title is rich text.

    Markup on the second line was drawn as "<sub>", markup on the first line lost the break.
    """
    _table(app)
    g = app.plot_xy("T", "x", ["y"])

    def draw(name: str, text: str) -> bytes:
        for axis in ("x", "y"):
            g.set_axis(axis, title=text)
        g.set_title(text)
        out = tmp_path / name
        g.export(str(out), dpi=100)
        return out.read_bytes()

    # "<br>" was drawn as a line break all along
    assert draw("lf.png", title) == draw("br.png", title.replace("\n", "<br>"))


def test_title_with_break_and_markup_of_an_old_file(app: tg.Session, tmp_path: Path) -> None:
    """R5-diffgui-1: files of 1.1.0 store the break as "<br>"; opening one gave the tags."""
    _table(app)
    g = app.plot_xy("T", "x", ["y"])
    title = "Stress<br>τ<sub>c</sub> / MPa"
    g.set_axis("x", title=title)
    g.set_title(title)
    g.export(str(tmp_path / "new.png"), dpi=100)
    path = tmp_path / "old.sciprj"
    app.save_project(str(path))
    text = path.read_text("utf-8")
    assert "Stress&#60;br>" in text
    path.write_text(text.replace("&#60;br>", "<br>"), "utf-8", newline="\n")
    app.open_project(str(path), force=True)
    app.graph(g.name).export(str(tmp_path / "old.png"), dpi=100)
    assert (tmp_path / "old.png").read_bytes() == (tmp_path / "new.png").read_bytes()


def test_colorbar_title_keeps_its_line_break(app: tg.Session, tmp_path: Path) -> None:
    """R5 lead: 'Z <i>v</i>\\nq' was drawn on one line."""
    app.create_matrix(name="M", data=[[1.0, 2.0, 3.0], [2.0, 4.0, 6.0], [3.0, 6.0, 9.0]])
    g = app.plot_heatmap("M")
    images = []
    for i, text in enumerate(("Z <i>v</i>\nq", "Z <i>v</i><br>q")):
        g.set_colorbar(title=text)
        out = tmp_path / f"{i}.png"
        g.export(str(out), dpi=100)
        images.append(out.read_bytes())
    assert images[0] == images[1]


# -- R5-diffgui-3 -------------------------------------------------------------------------------


def test_set_curve_style_moves_error_bars_and_titles(app: tg.Session, tmp_path: Path) -> None:
    """R5-diffgui-3: y_axis moved the curve only; bars and titles changed at the next opening."""
    app.create_table(
        name="T",
        data={"x": [1, 2, 3], "y": [1, 3, 5], "z": [100, 300, 520], "e": [10, 10, 10]},
    )
    g = app.plot_xy("T", "x", ["y", "z"])
    g.add_error_bars("e", curve_index=1)

    def state(gr: tg.GraphProxy) -> Tuple[Any, ...]:
        lay = _layer(gr)
        curves = [(c["title"], c["y_axis"]) for c in lay["curves"]]
        return curves, lay["axes"]["y"]["max"], _title(gr, "y"), _title(gr, "right")

    g.set_curve_style(1, y_axis="right")
    moved = state(g)
    assert [ax for _, ax in moved[0]] == ["y", "right", "right"], moved
    assert moved[1] < 10, moved
    assert moved[2] == "y"
    g = _reopen(app, g, tmp_path / "eb.sciprj")
    assert state(g) == moved
    g.set_curve_style(1, y_axis="left")
    assert [c["y_axis"] for c in _layer(g)["curves"]] == ["y"] * 3


# -- R5-diffgui-5 -------------------------------------------------------------------------------


def _frame(g: tg.GraphProxy) -> List[int]:
    return g.inspect()["layers"][0]["canvas_rect_px"]


_FRAME_EDITS: Dict[str, Callable[[tg.Session, tg.GraphProxy], Any]] = {
    "x_title": lambda s, g: g.set_axis("x", title="two\nlines"),
    "y_title": lambda s, g: g.set_axis("y", title="q"),
    "limits_and_title": lambda s, g: g.set_axis("y", lim=[0, 100000], title="q"),
    "graph_title": lambda s, g: g.set_title("TT"),
    "font": lambda s, g: g.set_axis("x", font_size=30),
    "right_axis": lambda s, g: g.set_curve_style(1, y_axis="right"),
    "legend": lambda s, g: g.set_legend(position="outside_right"),
    "column_name": lambda s, g: s.call(
        "table.set_column_meta", table="T", col="y", long_name="Stress", units="MPa"
    ),
}


@pytest.mark.parametrize("edit", sorted(_FRAME_EDITS))
def test_locked_frame_keeps_its_shape(app: tg.Session, tmp_path: Path, edit: str) -> None:
    """R5-diffgui-5: with the 1:1 lock a title, font or legend change left a frame of 483 x 524."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    _, _, w, h = _frame(g)
    assert w == h
    _FRAME_EDITS[edit](app, g)
    after = _frame(g)
    assert abs(after[2] - after[3]) <= 1, after
    g = _reopen(app, g, tmp_path / "lock.sciprj")
    assert _frame(g) == after


def test_locked_frame_ratio_and_unlocked_frame(app: tg.Session, tmp_path: Path) -> None:
    """R5-diffgui-5: other ratios are kept as well; without the lock the layer rules as before."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    g.set_aspect_ratio(1.6)
    g.set_title("T")
    _, _, w, h = _frame(g)
    assert abs(w - 1.6 * h) <= 1.5, (w, h)

    g.set_aspect_ratio(False)
    before = g.inspect()["layers"][0]["layer_rect_px"]
    height = _frame(g)[3]
    g.set_title("two\nlines")
    _, _, w, h = _frame(g)
    path = tmp_path / "free.sciprj"
    app.save_project(str(path))
    if "<ToriFrameSize" in path.read_text("utf-8"):  # a remembered page can have a fixed frame
        assert abs(w - h) <= 1, (w, h)
        return
    assert g.inspect()["layers"][0]["layer_rect_px"] == before
    assert h < height


def test_locked_frame_in_a_batch_and_undo(app: tg.Session) -> None:
    """R5-diffgui-5: also inside a batch, and undo gives the first frame back."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    first = _frame(g)
    with app.batch():
        g.set_axis("y", title="q")
        g.set_title("TT")
    _, _, w, h = _frame(g)
    assert abs(w - h) <= 1, (w, h)
    app.call("app.undo")
    assert _frame(g) == first


# -- R5-diffgui-6 -------------------------------------------------------------------------------


def test_inset_axis_colour_survives_ui_style(app: tg.Session) -> None:
    """R5-diffgui-6: the right axis of an inset turned black when the UI style was switched."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    g.set_curve_style(1, y_axis="right")
    g.sync_axis_color("right")
    g.add_inset(2, 4, 2, 6)

    def colours() -> List[Tuple[str, str]]:
        axes = [lay["axes"]["right"] for lay in g.inspect()["layers"]]
        return [(a["axis_color"], a["numbers_color"]) for a in axes]

    before = colours()
    assert before[1] == before[0] and before[0][0] != "#000000", before
    style = app.get_ui_style()["style"]
    try:
        app.call("app.set_ui_style", style="origin")
        app.call("app.set_ui_style", style="torigraph")
        assert colours() == before
    finally:
        app.call("app.set_ui_style", style=style)


# -- R5-statefuzz-4 -----------------------------------------------------------------------------


def _windows(app: tg.Session) -> Dict[str, bool]:
    return {w["name"]: w["hidden"] for w in app.list_windows()}


def test_shown_result_sheet_does_not_take_the_titles(app: tg.Session, tmp_path: Path) -> None:
    """R5-statefuzz-4: a result sheet that was looked at counted as data; both titles vanished."""
    _table(app)
    g = app.plot_xy("T", "x", ["y"])
    titles = (_title(g, "x"), _title(g, "y"))
    assert titles == ("x", "y")
    before = set(_windows(app))
    app.call("signal.smooth", graph=g.name, curve=0, method="average", window=3)
    sheet = (set(_windows(app)) - before).pop()
    assert _windows(app)[sheet] is True
    app.call("app.activate_window", name=sheet)
    assert _windows(app)[sheet] is False
    app.call("table.set_column_meta", table="T", col="w", units="s")
    assert (_title(g, "x"), _title(g, "y")) == titles
    for _ in range(2):  # the second time the sheet comes from the file
        g = _reopen(app, g, tmp_path / "sheet.sciprj")
        assert (_title(g, "x"), _title(g, "y")) == titles


def test_redo_brings_a_result_sheet_back_hidden(app: tg.Session) -> None:
    """R5-statefuzz-4: redo showed the hidden result sheet and the titles were cleared."""
    _table(app)
    g = app.plot_xy("T", "x", ["y"])
    before = set(_windows(app))
    app.call("signal.smooth", graph=g.name, curve=0, method="average", window=3)
    sheet = (set(_windows(app)) - before).pop()
    steps = 0
    while sheet in _windows(app) and steps < 6:
        app.call("app.undo")
        steps += 1
    assert sheet not in _windows(app)
    for _ in range(steps):
        app.call("app.redo")
    assert _windows(app)[sheet] is True
    assert (_title(g, "x"), _title(g, "y")) == ("x", "y")


# -- R5-statefuzz-5 -----------------------------------------------------------------------------


@pytest.mark.parametrize(
    "meta", [{"units": "MPa"}, {"long_name": "Stress"}, {"units": "MPa", "long_name": "Stress"}]
)
def test_automatic_title_goes_with_its_column(
    app: tg.Session, tmp_path: Path, meta: Dict[str, str]
) -> None:
    """R5-statefuzz-5: with two curves 'Y / MPa' or 'Stress' stayed after undo and clearing."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    empty = _title(g, "y")
    app.call("table.set_column_meta", table="T", col="y", **meta)
    named = _title(g, "y")
    assert named != empty
    app.call("app.undo")
    assert _title(g, "y") == empty
    app.call("app.redo")
    assert _title(g, "y") == named
    g = _reopen(app, g, tmp_path / "auto.sciprj")
    assert _title(g, "y") == named
    app.call("table.set_column_meta", table="T", col="y", **{k: "" for k in meta})
    assert _title(g, "y") == empty


def test_typed_title_stays_when_the_columns_change(app: tg.Session) -> None:
    """R5-statefuzz-5: a typed title is not touched by unit changes."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    g.set_axis("y", title="Load")
    app.call("table.set_column_meta", table="T", col="y", units="MPa", long_name="Stress")
    app.call("table.set_column_meta", table="T", col="y", units="", long_name="")
    assert _title(g, "y") == "Load"


def test_move_curve_title_does_not_depend_on_the_way(app: tg.Session, tmp_path: Path) -> None:
    """R5 lead: redo and reopening gave another title than graph.move_curve itself."""
    _table(app)
    g = app.plot_xy("T", "x", ["y", "z"])
    app.call("table.set_column_meta", table="T", col="y", units="MPa", long_name="S")
    first = _title(g, "y")
    app.call("graph.move_curve", graph=g.name, curve=1, direction="down")
    moved = _title(g, "y")
    app.call("app.undo")
    assert _title(g, "y") == first
    app.call("app.redo")
    assert _title(g, "y") == moved
    g = _reopen(app, g, tmp_path / "move.sciprj")
    assert _title(g, "y") == moved


# -- R5-figures-9 -------------------------------------------------------------------------------


@pytest.mark.parametrize(
    "typed, expected",
    [
        ("Position (from surface)", None),
        ("Yield (theoretical)", None),
        ("Sensitivity (True Positive Rate)", None),
        ("PC1 (50.0%)", None),
        ("Difference (A - B)", None),
        ("Toughness (T-L)", None),
        ("Hardness (T6)", None),
        ("Pressure (H2)", None),
        ("Size (grain)", None),
        ("Width (10 nm)", None),
        ("Count (a.u.)", None),
        ("Stress (MPa)", "Stress / MPa"),
        ("Rate (10^3 s^-1)", "Rate / 10<sup>3</sup> s<sup>-1</sup>"),
        ("Toughness (MPa m^1/2)", "Toughness / MPa m<sup>1/2</sup>"),
        ("Toughness (MPa√m)", "Toughness / MPa√m"),
        ("Heat (J/(mol K))", "Heat / J/(mol K)"),
        ("Heat (kJ mol⁻¹)", "Heat / kJ mol⁻¹"),
        ("Content (mass%)", "Content / mass%"),
        ("Content (at. %)", "Content / at. %"),
        ("Hydrogen (wppm)", "Hydrogen / wppm"),
        ("Hardness (HV0.3)", "Hardness / HV0.3"),
        ("Potential (V vs. SHE)", "Potential / V vs. SHE"),
        ("Energy (eV/atom)", "Energy / eV/atom"),
        ("Rate (°C/min)", "Rate / °C/min"),
        ("Time (s)", "Time / s"),
        ("Inverse (1/K)", "Inverse / 1/K"),
        ("Density (g/cm3)", "Density / g/cm3"),
        ("Intensity (counts)", "Intensity / counts"),
        ("Load (kN)", "Load / kN"),
        ("Rate (µm·h⁻¹)", "Rate / µm·h⁻¹"),
        ("時間 (分)", "時間 / 分"),
        ("濃度 (質量%)", "濃度 / 質量%"),
    ],
)
def test_preset_converts_units_only(app: tg.Session, typed: str, expected: Any) -> None:
    """R5-figures-9: "Yield (theoretical)" became "Yield / theoretical"."""
    _table(app)
    g = app.plot_xy("T", "x", ["y"])
    g.set_axis("x", title=typed)
    app.call("graph.apply_style_preset", graph=g.name, preset="isij_85mm")
    assert _title(g, "x") == (expected or typed)


# -- R5-figures-12 ------------------------------------------------------------------------------


def test_colorbar_title_script_markup(app: tg.Session) -> None:
    """R5-figures-12: "s^{-1}" was drawn literally in a colour bar title."""
    app.create_matrix(name="M", data=[[1.0, 2.0], [3.0, 4.0]])
    want = "Strain rate (s<sup>-1</sup>)"
    g = app.plot_heatmap("M")
    g.set_colorbar(title="Strain rate (s^{-1})")
    assert _layer(g)["spectrograms"][0]["colorbar_title"] == want
    g = app.plot_heatmap("M", colorbar_title="Strain rate (s^{-1})")
    assert _layer(g)["spectrograms"][0]["colorbar_title"] == want


# -- reference line labels ---------------------------------------------------------------------


@pytest.mark.parametrize("orientation", ["horizontal", "vertical"])
def test_reference_line_label_with_a_line_break(
    app: tg.Session, tmp_path: Path, orientation: str
) -> None:
    """R5 lead: a label of two lines was drawn in the height of one, its letters were cut."""
    from PIL import Image

    _table(app)

    def ink(label: str) -> int:
        g = app.plot_xy("T", "x", ["y"])
        g.set_axis("x", lim=[0, 10])
        g.set_axis("y", lim=[0, 10])
        g.add_reference_line(8, orientation, label=label, color="#ff0000")
        out = tmp_path / "ref.png"
        g.export(str(out), dpi=100)
        with Image.open(out) as im:
            data = im.convert("RGB").tobytes()
        rgb = zip(data[::3], data[1::3], data[2::3])
        return sum(1 for r, gr, b in rgb if r > 100 and gr < 60 and b < 60)

    empty = ink("")
    one = ink("HHH") - empty
    assert one > 20
    assert ink("HHH\nHHH") - empty > 1.8 * one


# -- legend labels -----------------------------------------------------------------------------


def test_legend_labels_stay_when_another_sheet_is_shown(app: tg.Session, tmp_path: Path) -> None:
    """R5 lead: 'D / E / B' became three times the shared long name after an unrelated undo.

    Showing another sheet of the workbook hides the sheet of the curves.
    """
    _table(app)
    app.create_table(name="T2", data={"a": [1, 2], "b": [3, 4]})
    g = app.plot_xy("T", "x", ["y", "z", "w"])
    for col in ("y", "z", "w"):
        app.call("table.set_column_meta", table="T", col=col, long_name="Load")
    label = _layer(g)["legend_text"]
    assert "Load" not in label
    app.call("workbook.create", name="WB", tables=["T", "T2"])
    app.call("app.activate_window", name="T2")
    assert _windows(app)["T"] is True
    app.call("table.set_column_meta", table="T2", col="b", units="s")
    assert _layer(g)["legend_text"] == label
    app.call("app.undo")
    assert _layer(g)["legend_text"] == label
    g = _reopen(app, g, tmp_path / "labels.sciprj")
    assert _layer(g)["legend_text"] == label


# -- R10-annot-5 --------------------------------------------------------------------------------


@pytest.mark.parametrize("width", [0.3, 1.5, 2.4, 3])
def test_arrow_width_is_not_rounded(app: tg.Session, tmp_path: Path, width: float) -> None:
    """R10-annot-5: add_arrow(width=1.5) drew a line of 2, 0.3 one of 1; the script wrote 2."""
    _table(app)
    g = app.plot_xy("T", "x", ["y"])
    g.add_arrow(1, 2, 4, 4, width=width)

    def widths(gr: tg.GraphProxy, name: str) -> Tuple[float, float]:
        path = tmp_path / name
        app.save_project(str(path))
        line = next(s for s in path.read_text("utf-8").splitlines() if s.startswith("<line>"))
        return gr.inspect()["layers"][0]["arrows"][0]["width"], float(line.split("\t")[5])

    assert widths(g, "first.sciprj") == (width, width)
    code = g.to_python_script()
    assert f"width={width}," in next(s for s in code.splitlines() if ".add_arrow(" in s)


# -- R10 leads ----------------------------------------------------------------------------------


def test_numeric_entity_in_a_text_survives(app: tg.Session, tmp_path: Path) -> None:
    """R10 lead: "a&#60;b" was stored as "a<b"; "<b" was then read as a tag and disappeared."""
    _table(app)
    g = app.plot_xy("T", "x", ["y"])
    g.add_text("a&#60;b &lt;c&gt; &amp; x<sup>2</sup>", x=1.5, y=4)

    def draw(gr: tg.GraphProxy, name: str) -> bytes:
        gr.export(str(tmp_path / name), dpi=100)
        return (tmp_path / name).read_bytes()

    first = draw(g, "first.png")
    g.undo()
    assert draw(g, "undone.png") != first
    g.redo()
    assert draw(g, "redone.png") == first
    g = _reopen(app, g, tmp_path / "entity.sciprj")
    assert draw(g, "opened.png") == first


def test_tick_format_replaces_category_names_for_good(app: tg.Session, tmp_path: Path) -> None:
    """R10 lead: names replaced by numbers came back when the project was opened again."""
    app.create_table(name="C", data={"asRolled": [1, 2, 3, 4], "T6": [2, 4, 5, 7]})
    g = app.plot_box("C", ["asRolled", "T6"])

    def draw(gr: tg.GraphProxy, name: str) -> bytes:
        gr.export(str(tmp_path / name), dpi=100)
        return (tmp_path / name).read_bytes()

    names = draw(g, "names.png")
    g.set_axis("x", tick_format="f", precision=1)
    numbers = draw(g, "numbers.png")
    assert numbers != names
    g.undo()
    assert draw(g, "undone.png") == names
    g.redo()
    assert draw(g, "redone.png") == numbers
    g = _reopen(app, g, tmp_path / "numbers.sciprj")
    assert draw(g, "opened.png") == numbers

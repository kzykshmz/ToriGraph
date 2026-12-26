"""Regression tests for project I/O and script export (review round 1)."""

from __future__ import annotations

import ast
from pathlib import Path
from typing import Any, Dict, Iterator

import pytest

import torigraph as tg


@pytest.fixture()
def fresh_app(torigraph_exe: Path) -> Iterator[tg.Session]:
    """A session of its own: the tests replace the project."""
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        app.new_project(force=True)
        yield app


def _right_colors(app: tg.Session, graph: str) -> Dict[str, Any]:
    right = app.call("graph.inspect", graph=graph)["layers"][0]["axes"]["right"]
    return {k: v for k, v in right.items() if "color" in k}


def test_right_axis_and_titles_survive_undo_and_reopen(fresh_app: tg.Session, tmp_path: Path) -> None:
    app = fresh_app
    c = app.create_table({"x": [1.0, 2, 3, 4], "y": [1.0, 4, 9, 16], "z": [3.0, 1, 4, 1]}, name="C")
    h = app.plot_xy(c, "x", ["y", "z"], graph_name="H")
    h.set_curve_style(1, y_axis="right", color="#ff0000")
    before_h = _right_colors(app, "H")
    title = "T <-- 5\nz"
    h.set_axis("x", title=title)
    h.set_title("Al<5%\nZn")
    h.set_axis("y", max=50)
    app.undo(graph="H")

    def titles() -> tuple:
        layer = app.call("graph.inspect", graph="H")["layers"][0]
        return layer["axes"]["x"]["title"], layer["title"]

    assert titles() == (title, "Al<5%\nZn")
    assert _right_colors(app, "H") == before_h
    # Building other graphs adds worksheets; that must not recolour H either.
    app.plot_histogram_cumulative(c, "y", graph_name="K")
    app.plot_pareto(c, "x", "y", graph_name="P")
    assert _right_colors(app, "H") == before_h
    before = {n: _right_colors(app, n) for n in ("H", "K", "P")}
    prj = tmp_path / "axes.sciprj"
    app.save_project(prj)
    app.open_project(prj, force=True)
    assert {n: _right_colors(app, n) for n in ("H", "K", "P")} == before
    assert titles() == (title, "Al<5%\nZn")


def test_to_python_keeps_percent_digits_in_user_text(fresh_app: tg.Session) -> None:
    app = fresh_app
    title, text, column = "wt%2 A%1", "95%1 text %L1 50%\uff11", "e%3%2"
    t = app.create_table({"x": [1.0, 2, 3], "y": [1.0, 4, 9], column: [0.1, 0.2, 0.3]}, name="T")
    g = app.plot_xy(t, "x", "y", graph_name="G", y_err=column)
    g.set_title(title)
    g.add_text(text, 2, 3)
    script = g.to_python_script()
    literals = {
        n.value
        for n in ast.walk(ast.parse(script))
        if isinstance(n, ast.Constant) and isinstance(n.value, str)
    }
    assert {title, text, column} <= literals, script


def test_append_into_untitled_project_does_not_adopt_the_file(
    fresh_app: tg.Session, tmp_path: Path
) -> None:
    app = fresh_app
    app.create_table({"x": [1.0, 2.0]}, name="Library")
    library = tmp_path / "library.sciprj"
    app.save_project(library)
    app.new_project(force=True)
    content = library.read_bytes()
    app.create_table({"x": [7.0]}, name="Mine")
    app.open_project(library, append=True)
    with pytest.raises(tg.ToriGraphError):
        app.save_project()  # still untitled: a path is required
    assert library.read_bytes() == content

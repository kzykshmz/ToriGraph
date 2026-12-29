"""Live regressions for scripts that work while the user does (independent review, round 12)."""

from __future__ import annotations

from pathlib import Path
from typing import Any, Dict, Iterator, List, Tuple

import pytest

import torigraph as tg


@pytest.fixture()
def app(tg_app: tg.Session) -> Iterator[tg.Session]:
    tg_app.new_project(force=True)
    yield tg_app
    tg_app.new_project(force=True)


def _unsaved(app: tg.Session) -> bool:
    """new_project(force=False) refuses to drop changes that are not saved."""
    try:
        app.new_project(force=False)
    except tg.RpcError as err:
        assert "unsaved changes" in str(err), err
        return True
    return False


def test_every_stored_change_of_a_graph_counts_as_unsaved(app: tg.Session, tmp_path: Path) -> None:
    app.create_table(name="T", data={"x": [1, 2, 3, 4], "y": [1, 4, 2, 5], "e": [1, 1, 1, 1]})
    app.call("matrix.create", name="M", rows=6, cols=6)
    app.call("matrix.set_data", matrix="M", data=[[float(i * j) for i in range(6)] for j in range(6)])
    app.call("plot.xy", table="T", x_col="x", y_cols=["y"], graph_name="G")
    app.call("plot.3d_matrix", matrix="M", graph_name="S")
    changes: List[Tuple[str, Dict[str, Any]]] = [
        ("graph.set_title", {"graph": "G", "title": "control"}),
        ("graph.add_text", {"graph": "G", "text": "note", "x": 2.0, "y": 3.0}),
        ("graph.add_arrow", {"graph": "G", "x1": 1.0, "y1": 1.0, "x2": 2.0, "y2": 3.0}),
        ("graph.set_grid", {"graph": "G", "x_major": True, "y_major": True}),
        ("graph.set_curve_style", {"graph": "G", "curve": 0, "color": "#00aa00", "line_width": 4}),
        ("graph.set_curve_style", {"graph": "G", "curve": 0, "marker": "s", "symbol_size": 11}),
        ("graph.set_curve_style", {"graph": "G", "curve": 0, "fill_area": True}),
        ("plot.add_error_bars", {"graph": "G", "table": "T", "curve": "y", "err_col": "e"}),
        ("graph.set_3d_options", {"graph": "S", "title": "surface"}),
        ("graph.set_3d_options", {"graph": "S", "mesh_line_width": 3}),
        ("graph.set_3d_options", {"graph": "S", "colormap": "plasma"}),
    ]
    lost = []
    for i, (method, params) in enumerate(changes):
        app.save_project(str(tmp_path / f"p{i}.sciprj"))
        app.call(method, **params)
        if not _unsaved(app):
            lost.append((method, params))
            app.open_project(str(tmp_path / f"p{i}.sciprj"), force=True)
    assert not lost


def test_calls_that_change_nothing_leave_the_project_saved(app: tg.Session, tmp_path: Path) -> None:
    app.create_table(name="T", data={"x": [1, 2, 3, 4], "y": [1, 4, 2, 5]})
    app.call("matrix.create", name="M", rows=6, cols=6)
    app.call("matrix.set_data", matrix="M", data=[[float(i * j) for i in range(6)] for j in range(6)])
    app.call("plot.xy", table="T", x_col="x", y_cols=["y"], graph_name="G")
    app.call("plot.3d_matrix", matrix="M", graph_name="S")
    app.call("graph.set_3d_options", graph="S", title="surface")
    app.save_project(str(tmp_path / "p.sciprj"))
    app.call("graph.get_info", graph="G")
    app.call("graph.set_3d_options", graph="S", title="surface")
    app.call("graph.export", graph="G", path=str(tmp_path / "g.png"))
    assert not _unsaved(app)

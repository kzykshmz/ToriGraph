"""Regression tests for the curves over histograms and for the legend beside a pie."""

from __future__ import annotations

from pathlib import Path
from statistics import NormalDist
from typing import Any, Dict, List

import pytest

import torigraph as tg


def _normal(mean: float, sd: float, n: int = 60) -> List[float]:
    return [NormalDist(mean, sd).inv_cdf((i + 0.5) / n) for i in range(n)]


def _table(app: tg.Session) -> tg.TableProxy:
    app.call("app.new_project", force=True)
    return app.create_table({"A": _normal(0, 1), "B": _normal(2, 0.2)}, name="T")


def _curves(app: tg.Session, graph: Any) -> List[Dict[str, Any]]:
    info = app.call("graph.get_info", graph=getattr(graph, "name", graph))
    return [c for layer in info["layers"] for c in layer["curves"]]


def _shown(app: tg.Session, graph: Any) -> List[Any]:
    """Bins of each histogram and the peak of each distribution curve of the graph."""
    shown: List[Any] = []
    for curve in _curves(app, graph):
        table = curve["y_column"].rsplit("_", 1)[0]
        if table.startswith("HistPdf"):
            values = [v for v in app.table(table).get_column(1) if v is not None]
            shown.append(round(max(values), 6))
        else:
            shown.append(curve["points"])
    return shown


def _fresh(app: tg.Session, columns: List[str]) -> List[Any]:
    return _shown(app, app.plot_histogram(app.table("T"), columns, overlay_pdf=True))


def _copies(app: tg.Session, graph: tg.GraphProxy, how: str) -> List[Any]:
    if how == "clone":
        return [graph, app.graph(app.clone_window(graph.name)["name"])]
    if how == "batch":
        return [graph, graph.batch_clone(["T"])["cloned_graphs"][0]]
    return [app.merge_graphs([graph, app.clone_window(graph.name)["name"]], cols=2)]


@pytest.mark.parametrize("how", ["clone", "batch", "merge"])
@pytest.mark.parametrize("reopen", [False, True])
def test_edit_with_copied_histograms(
    tg_app: tg.Session, tmp_path: Path, how: str, reopen: bool
) -> None:
    table = _table(tg_app)
    graph = tg_app.plot_histogram(table, ["A", "B"], overlay_pdf=True)
    graphs = _copies(tg_app, graph, how)
    names = [g if isinstance(g, str) else g.name for g in graphs]
    if reopen:
        path = tmp_path / "copies.sciprj"
        tg_app.save_project(path)
        tg_app.open_project(path, force=True)
    for row, value in enumerate((-2.0, 5.0, 0.1, 9.0)):
        tg_app.table("T").set_cell(row, 0, value)
        want = _fresh(tg_app, ["A", "B"])
        for name in names:
            assert _shown(tg_app, name) == want * (2 if how == "merge" else 1)


@pytest.mark.parametrize("how", ["clone", "batch"])
def test_each_copy_has_the_curve_for_its_own_bins(
    tg_app: tg.Session, tmp_path: Path, how: str
) -> None:
    table = _table(tg_app)
    both = _fresh(tg_app, ["A", "B"])
    alone = _fresh(tg_app, ["A"])
    assert alone[1] > 4 * both[2]  # wide bins, high counts
    graph = tg_app.plot_histogram(table, ["A", "B"], overlay_pdf=True)
    copy = tg_app.graph(getattr(c := _copies(tg_app, graph, how)[1], "name", c))
    copy.remove_curve(1)
    assert _shown(tg_app, copy)[:2] == alone
    assert _shown(tg_app, graph) == both

    copy.undo()
    assert _shown(tg_app, copy) == both
    copy.redo()
    assert _shown(tg_app, copy)[:2] == alone
    assert _shown(tg_app, graph) == both

    path = tmp_path / "own_bins.sciprj"
    tg_app.save_project(path)
    tg_app.open_project(path, force=True)
    assert _shown(tg_app, copy)[:2] == alone
    assert _shown(tg_app, graph) == both
    tg_app.table("T").set_cell(3, 0, 6.0)
    assert _shown(tg_app, copy)[:2] == _fresh(tg_app, ["A"])
    assert _shown(tg_app, graph) == _fresh(tg_app, ["A", "B"])


def test_repeated_normality_test_replaces_the_last_one(tg_app: tg.Session) -> None:
    table = _table(tg_app)
    graph = tg_app.plot_histogram(table, ["A", "B"])
    for col in ("A", "B", "A", "B"):
        tg_app.normality(table, col, graph=graph.name)
    assert len(_curves(tg_app, graph)) == 4
    table.set_cell(0, 0, -3.0)
    tg_app.normality(table, "A", graph=graph.name)
    assert len(_curves(tg_app, graph)) == 4

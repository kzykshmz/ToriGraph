"""Regression tests of the review: results that follow their data in copied graphs."""
from __future__ import annotations

import math

import pytest

pytestmark = pytest.mark.app

N = 64
X = [0.1 * i for i in range(N)]


def _wave(amplitude):
    return [amplitude * math.sin(v) for v in X]


def _graph(app, table="FL", graph="FLG"):
    t = app.create_table(data={"x": X, "y": _wave(1.0)}, name=table)
    g = app.plot_xy(t.name, "x", ["y"], graph_name=graph)
    app.call("signal.iir_filter", graph=g.name, cutoff=2.0, order=2)
    assert len(_tops(app, g.name)) == 2
    return t, g.name


def _tops(app, graph):
    """Largest Y value of each curve, layer by layer."""
    info = app.call("graph.inspect", graph=graph, include_ticks=False, diagnose=False)
    return [c["y_max"] for layer in info["layers"] for c in layer["curves"]]


def test_result_of_a_duplicated_graph_follows_the_data(tg_app):
    t, g = _graph(tg_app)
    copy = tg_app.clone_window(g, "FLcopy")["name"]
    t.set_column("y", _wave(10.0))
    assert _tops(tg_app, copy) == pytest.approx(_tops(tg_app, g))
    assert min(_tops(tg_app, copy)) > 5.0


@pytest.mark.parametrize("close_sources", [False, True])
def test_result_of_a_merged_graph_follows_the_data(tg_app, close_sources):
    t, g = _graph(tg_app)
    other = tg_app.plot_xy(t.name, "x", ["y"], graph_name="FLother").name
    merged = tg_app.merge_graphs([g, other], cols=2, close_sources=close_sources).name
    t.set_column("y", _wave(10.0))
    tops = _tops(tg_app, merged)
    assert len(tops) == 3
    assert min(tops) > 5.0


def test_deleted_result_curve_stays_deleted(tg_app):
    t, g = _graph(tg_app)
    tg_app.call("plot.remove_curve", graph=g, curve=1)
    t.set_cell(3, "y", 0.5)
    assert len(_tops(tg_app, g)) == 1


def test_undo_of_the_deletion_brings_the_link_back(tg_app):
    t, g = _graph(tg_app)
    tg_app.call("plot.remove_curve", graph=g, curve=1)
    tg_app.call("app.undo", window=g)
    assert len(_tops(tg_app, g)) == 2
    t.set_column("y", _wave(10.0))
    tops = _tops(tg_app, g)
    assert len(tops) == 2
    assert min(tops) > 5.0

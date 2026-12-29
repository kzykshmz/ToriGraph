"""Plots of several columns when one of them has no values (review round 10)."""

from __future__ import annotations

import math
import warnings
from typing import Any, Callable, List, Tuple

import pytest

import torigraph as tg


@pytest.fixture()
def table(tg_app: tg.Session) -> tg.TableProxy:
    x = [float(i) for i in range(101)]
    peak = [3.0 * math.exp(-(((v - 60.0) / 4.0) ** 2)) for v in x]
    return tg_app.create_table(data={"x": x, "a": peak, "none": [None] * 101, "b": peak, "c": peak})


def _call(make: Callable[[], Any]) -> Tuple[Any, List[str]]:
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        result = make()
    return result, [str(w.message) for w in caught]


def _curves(graph: tg.GraphProxy) -> List[str]:
    return [c["title"].split("_")[-1] for c in graph.info()["layers"][0]["curves"]]


@pytest.mark.parametrize(
    "plot",
    [
        lambda app, t, y: app.plot_xy(t, "x", y),
        lambda app, t, y: app.plot_xy(t, "x", y, style="area"),
        lambda app, t, y: app.plot_bars(t, "x", y),
        lambda app, t, y: app.plot_waterfall(t, "x", y),
    ],
    ids=["xy", "area", "bars", "waterfall"],
)
def test_empty_column_is_left_out_and_named(tg_app: tg.Session, table: Any, plot: Any) -> None:
    graph, messages = _call(lambda: plot(tg_app, table, ["a", "none", "b", "c"]))
    assert _curves(graph) == ["a", "b", "c"]
    assert len(messages) == 1 and "'none'" in messages[0]
    graph, messages = _call(lambda: plot(tg_app, table, ["a", "b", "c"]))
    assert _curves(graph) == ["a", "b", "c"]
    assert messages == []


def test_error_bars_with_an_empty_first_column(tg_app: tg.Session) -> None:
    table = tg_app.create_table(
        data={"x": [1.0, 2.0], "none": [None, None], "b": [1.0, 2.0], "e": [0.1, 0.2], "d": [0.1, 0.1]}
    )
    graph, _ = _call(lambda: tg_app.plot_xy(table, "x", ["none", "b"], y_err_cols=[None, "e"], x_err_col="d"))
    assert _curves(graph) == ["b", "e", "d"]


def test_batch_peaks_reports_the_columns_after_an_empty_one(tg_app: tg.Session, table: Any) -> None:
    result, messages = _call(lambda: tg_app.batch_peaks(table, "x", ["a", "none", "b", "c"]))
    found = [row["Curve"].split("_")[-1] for row in result["summary"]["data"]]
    assert found == ["a", "b", "c"]
    assert len(messages) == 1 and "'none'" in messages[0]


def test_pasted_scale_keeps_the_copied_number_format(tg_app: tg.Session) -> None:
    """The copied format of a log axis is not replaced by powers of ten on a linear axis."""
    table = tg_app.create_table(data={"x": [1.0, 2.0, 3.0], "y": [1.0, 10.0, 1000.0]})
    source = tg_app.plot_xy(table, "x", "y")
    source.set_axis("y", scale="log10", min=1, max=1000)
    source.set_axis("y", tick_format="auto")
    target = tg_app.plot_xy(table, "x", "y")
    source.copy_format()
    target.paste_format(scopes="scales")

    def left(graph: tg.GraphProxy) -> Any:
        axis = graph.inspect()["layers"][0]["axes"]["y"]
        return axis["scale"], axis["tick_format"]

    assert left(source)[0] == "log10"
    assert left(target) == left(source)

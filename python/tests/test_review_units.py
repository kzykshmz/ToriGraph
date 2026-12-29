"""Units of analysis results: frequencies are in 1 / (unit of X), and values that do not exist are null."""

from __future__ import annotations

import datetime as dt
import math
from typing import Any, Dict, List

import pytest

import torigraph as tg

N = 128


def _signal(app: tg.Session, unit: str) -> Any:
    """Curves of a sine with 0.1 periods per unit of X, one point every 0.5 units."""
    x: List[Any] = [0.5 * i for i in range(N)]
    y = [math.sin(2 * math.pi * 0.1 * v) for v in x]
    if unit == "date":
        t0 = dt.datetime(2026, 12, 21, 9, 0)
        x = [(t0 + dt.timedelta(days=v)).strftime("%Y-%m-%d %H:%M:%S") for v in x]
    t = app.create_table(data={"x": x, "y": y, "z": y}, units={} if unit == "date" else {"x": unit})
    if unit == "date":
        t.set_meta("x", mode="datetime")
    return t, app.plot_xy(t, "x", ["y", "z"], style="line")


@pytest.mark.parametrize("kind", ["derivative", "stft", "cwt"])
def test_date_axis_stays_a_date_axis(tg_app: tg.Session, tmp_path: Any, kind: str) -> None:
    tg_app.new_project(force=True)
    t, g = _signal(tg_app, "date")
    t.set_meta("y", units="K")
    before = tg_app.list_windows()
    if kind == "derivative":
        tg_app.differentiate_curve(graph=g, curve=0)
    elif kind == "stft":
        tg_app.stft(graph=g, curve=0, window_size=32)
    else:
        tg_app.wavelet_cwt(graph=g, curve=0, scales=8)
    old = {w["name"] for w in before}
    new = [w["name"] for w in tg_app.list_windows() if w["name"] not in old]
    graph = [w["name"] for w in tg_app.list_windows() if w["name"] in new and w["type"] == "MultiLayer"][-1]

    def labels() -> List[str]:
        axis = tg_app.graph(graph).inspect()["layers"][0]["axes"]["x"]
        return axis["tick_labels"]

    shown = labels()
    assert shown and not any(s.startswith("246") for s in shown), shown
    if kind == "derivative":
        assert "K / d" in tg_app.graph(graph).info()["layers"][0]["axes"]["y"]["title"]
    path = tmp_path / "dates.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path), force=True)
    assert labels() == shown

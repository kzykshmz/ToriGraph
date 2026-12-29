"""Regression tests for calculations: X of a table FFT, decimal commas in formulas, matrix filters."""

from __future__ import annotations

import datetime as dt
import math
import os
from pathlib import Path
from typing import Any, Callable, List

import numpy as np
import pytest

import torigraph as tg


def _frequencies(app: tg.Session, **kw: Any) -> List[float]:
    data = app.table(app.fft(**kw)["table"]).get_data_dict()
    return sorted(float(f) for f in data[list(data)[0]])


SINE = [math.sin(2 * math.pi * i / 8) for i in range(64)]


# --- R12-regr11calc-2: names with a few numbers are no X for the FFT of a worksheet -------------


@pytest.mark.parametrize(
    "names",
    [
        ["10", "20"] + [f"s{i}" for i in range(62)],
        [f"s{i}" if i % 3 == 0 else str(i) for i in range(64)],
        ["10", "20", ""] + [str(10 * i) for i in range(4, 65)],
    ],
)
def test_fft_of_named_samples_uses_the_row_index(tg_app: tg.Session, names: List[str]) -> None:
    tg_app.new_project(force=True)
    t = tg_app.create_table({"name": names, "y": SINE})
    t.set_meta("name", mode="text")
    f = _frequencies(tg_app, table=t, real_col="y")
    assert len(f) == 64
    assert f[1] - f[0] == pytest.approx(1 / 64)


def test_fft_of_a_text_column_with_numbers_only(tg_app: tg.Session) -> None:
    tg_app.new_project(force=True)
    y: List[Any] = list(SINE)
    y[63] = None  # no sample, so its name does not matter
    t = tg_app.create_table({"x": [str(0.5 * i) for i in range(63)] + ["end"], "y": y})
    t.set_meta("x", mode="text")
    f = _frequencies(tg_app, table=t, real_col="y")
    assert len(f) == 63
    assert f[1] - f[0] == pytest.approx(1 / (63 * 0.5))


# --- R12-regr11calc-3: dates across the change to daylight saving time --------------------------


def test_fft_of_dates_is_the_same_from_table_and_graph(torigraph_exe: Path) -> None:
    old = os.environ.get("TZ")
    try:
        os.environ["TZ"] = "EST5EDT"  # for the ToriGraph process only
        app = tg.launch(exe_path=torigraph_exe, headless=True, language="en")
    finally:
        if old is None:
            os.environ.pop("TZ", None)
        else:
            os.environ["TZ"] = old
    with app:
        hours = [str(dt.datetime(2026, 3, 7) + dt.timedelta(hours=i)) for i in range(64)]
        t = app.create_table({"t": hours, "y": SINE})
        t.set_meta("t", mode="datetime")
        g = app.plot_xy(t, "t", ["y"], style="line")
        for kw in ({"table": t, "real_col": "y"}, {"graph": g, "curve": 0}):
            f = _frequencies(app, **kw)
            assert f[1] - f[0] == pytest.approx(24 / 64, rel=1e-6), kw

"""Regression tests for calculations: X of a table FFT, decimal commas in formulas, matrix filters."""

from __future__ import annotations

import datetime as dt
import math
import os
from pathlib import Path
from typing import Any, Callable, List

import pytest

import torigraph as tg

np = pytest.importorskip("numpy")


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


# --- R12-numcore-1: "1,5*x" was computed as 5*x --------------------------------------------------


def test_decimal_comma_in_a_formula_is_an_error(tg_app: tg.Session) -> None:
    app = tg_app
    app.new_project(force=True)
    t = app.create_table({"X": [1.0, 2, 3, 4, 5, 6], "Y": [2.0, 4, 6, 8, 10, 12], "Z": [3.0, 5, 7, 9, 11, 13], "F": [0.0] * 6})
    g = app.plot_xy(t, "X", ["Y", "Z"])
    m = app.create_matrix([[1.0, 2, 3, 4], [2.0, 3, 4, 5], [3.0, 4, 5, 6], [4.0, 5, 6, 7]])
    calls: List[Callable[[str], Any]] = [
        lambda c: t.set_formula("F", f"X*1{c}5"),
        lambda c: m.set_formula(f"0{c}5*i"),
        lambda c: app.plot_function(f"0{c}5*x", 0, 10, points=11),
        lambda c: app.plot_function([f"0{c}5*t", "t"], 0, 1, type="parametric", variable="t"),
        lambda c: app.plot_3d_function(f"0{c}5*x+y"),
        lambda c: app.fit_nonlinear(formula=f"a*x+0{c}5", param_names=["a"], graph=g, curve=0),
        lambda c: app.fit_global(formula=f"a*x+0{c}5", param_names=["a"], graph=g),
    ]
    calls.append(lambda c: app.fit_surface_3d(matrix=m, model="custom", formula=f"a*x+0{c}5*y+c"))
    for i, call in enumerate(calls):
        try:
            res = call(",")
        except tg.RpcError:
            pass
        else:  # as for every other formula with an error
            assert isinstance(res, dict) and (res.get("ok") is False or res.get("converged") is False), (i, res)
        if i == 0:
            assert t.get_column("F") == [None] * 6
        call(".")
    assert t.get_column("F") == pytest.approx([1.5 * k for k in range(1, 7)])


def test_commas_between_arguments_still_work(tg_app: tg.Session) -> None:
    tg_app.new_project(force=True)
    t = tg_app.create_table({"X": [1.0, 2, 3], "Y": [3.0, 2, 1], "F": [0.0] * 3})
    for formula, expected in (
        ("max(X,Y)", [3, 2, 3]),
        ("if(X>1,5,1)", [1, 5, 5]),
        ("k=2, k*X", [2, 4, 6]),
        ("k=2\nmin(k*X,\n5)", [2, 4, 5]),
        ('cell("Y",1)*X', [3, 6, 9]),
    ):
        t.set_formula("F", formula)
        assert t.get_column("F") == pytest.approx(expected), formula


# --- R12-numcore-3: the Sobel filter made a gradient from missing cells ---------------------------


def test_sobel_filter_keeps_missing_cells(tg_app: tg.Session) -> None:
    tg_app.new_project(force=True)
    z: List[List[Any]] = [[1000.0] * 9 for _ in range(9)]
    for r in (3, 4, 5):
        for c in (3, 4, 5):
            z[r][c] = None
    m = tg_app.create_matrix(9, 9)
    m.set_data(z)
    out = np.array(m.filter2d("sobel", in_place=False).to_numpy(), dtype=float)
    hole = np.zeros((9, 9), dtype=bool)
    hole[3:6, 3:6] = True
    assert np.isnan(out[hole]).all(), out
    assert (out[~hole] == 0).all(), out

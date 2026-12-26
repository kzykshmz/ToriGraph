"""Regression tests for the signal / curve-math review (IIR cutoffs, FFT gaps, defaults, fs steps)."""

from __future__ import annotations

import json
import math
from typing import Any, Dict, List, Optional, Sequence, Tuple

import pytest

import torigraph as tg


def _table(app: tg.Session, **cols: Sequence[Optional[float]]) -> tg.Table:
    return app.create_table(data={k: list(v) for k, v in cols.items()})


def _columns(app: tg.Session, name: str) -> List[List[Optional[float]]]:
    t = app.table(name)
    return [t.get_column(c.get("name") or c.get("label")) for c in t.info()["columns"]]


def _plot(app: tg.Session, x: Sequence[float], y: Sequence[Optional[float]]) -> Tuple[Any, Any]:
    t = _table(app, x=x, y=y)
    return t, app.plot_xy(t, x_col="x", y_cols=["y"])


def _output_y(app: tg.Session, curve: str) -> List[float]:
    table, col = curve.rsplit("_", 1)
    return app.table(table).get_column(col)


def _amplitude(y: Sequence[float], f: float, fs: float) -> float:
    """Amplitude of the f component over the middle half (whole periods, away from the ends)."""
    period = int(round(fs / f))
    lo = (len(y) // 4 // period) * period
    hi = lo + (len(y) // 2 // period) * period
    w = 2 * math.pi * f / fs
    s = sum(y[i] * math.sin(w * i) for i in range(lo, hi))
    c = sum(y[i] * math.cos(w * i) for i in range(lo, hi))
    return 2 * math.hypot(s, c) / (hi - lo)


# ------------------------------------------------------------------ IIR cutoff


def test_iir_low_cutoffs_are_honoured(tg_app: tg.Session) -> None:
    fs, f = 10000.0, 2.0
    n = 20000
    x = [i / fs for i in range(n)]
    _, g = _plot(tg_app, x, [math.sin(2 * math.pi * f * v) for v in x])
    for mode, fc in (("lowpass", 0.5), ("lowpass", 2.0), ("highpass", 0.5), ("highpass", 2.0)):
        r = tg_app.iir_filter(graph=g, curve=0, mode=mode, order=2, cutoff=fc)
        got = _amplitude(_output_y(tg_app, r["output_curve"]), f, fs)
        ratio = (f / fc) ** 4
        # filtfilt: |H|^2 of an order-2 Butterworth section
        want = 1 / (1 + ratio) if mode == "lowpass" else ratio / (1 + ratio)
        assert got == pytest.approx(want, abs=0.03), (mode, fc)


@pytest.mark.parametrize(
    "kw",
    [
        {"mode": "lowpass", "cutoff": 200.0},
        {"mode": "highpass", "cutoff": 50.0},
        {"mode": "lowpass", "cutoff": 1e-6},
        {"mode": "bandpass", "cutoff": 10.0, "cutoff_high": 80.0},
    ],
)
def test_iir_refuses_cutoffs_it_cannot_apply(tg_app: tg.Session, kw: Dict[str, Any]) -> None:
    x = [i / 100.0 for i in range(200)]
    _, g = _plot(tg_app, x, [math.sin(2 * math.pi * 3 * v) for v in x])
    with pytest.raises(tg.RpcError, match="cutoff"):
        tg_app.iir_filter(graph=g, curve=0, order=2, **kw)
    # The upper cutoff means nothing to a low-pass filter.
    r = tg_app.iir_filter(graph=g, curve=0, order=2, mode="lowpass", cutoff=10.0, cutoff_high=80.0)
    assert r["ok"]


# ------------------------------------------------------------------ FFT of a table with gaps


def _signal() -> Tuple[List[float], List[float]]:
    x = [0.1 * i for i in range(64)]
    return x, [10 + math.sin(2 * math.pi * 1.25 * v) for v in x]


def _spectrum(app: tg.Session, **kw: Any) -> Tuple[List[float], List[float]]:
    cols = _columns(app, app.fft(normalize=False, **kw)["table"])
    return cols[0], cols[3]


def test_fft_table_leaves_out_masked_and_blank_rows(tg_app: tg.Session) -> None:
    x, y = _signal()
    bad = y[:20] + [1000.0] + y[21:]
    t, g = _plot(tg_app, x, bad)
    t.mask_rows([20])
    freq, amp = _spectrum(tg_app, table=t, real_col="y")
    assert len(amp) == 63
    assert amp[0] == pytest.approx(630, abs=1) and max(amp[1:4]) < 0.5
    ref_freq, ref_amp = _spectrum(tg_app, graph=g, curve=0)
    assert amp == pytest.approx(ref_amp, abs=1e-6) and freq == pytest.approx(ref_freq)

    blank: List[Optional[float]] = [*y[:20], None, *y[21:]]
    _, amp_blank = _spectrum(tg_app, table=_table(tg_app, x=x, y=blank), real_col="y")
    assert amp_blank == pytest.approx(ref_amp, abs=1e-6)

    # The interval given by the caller is that of the rows; the peak stays at 1.25 Hz.
    freq, amp = _spectrum(tg_app, table=t, real_col="y", sampling=0.1)
    assert freq[max(range(1, 32), key=lambda i: amp[i])] == pytest.approx(1.25, abs=0.03)
    assert freq == pytest.approx(ref_freq)


def test_fft_table_ignores_trailing_blank_rows(tg_app: tg.Session) -> None:
    _, y = _signal()
    t = _table(tg_app, a=[float(i) for i in range(100)], y=[*y, *([None] * 36)])
    _, amp = _spectrum(tg_app, table=t, real_col="y")
    assert len(amp) == 64
    assert amp[8] == pytest.approx(32, abs=1e-6) and max(amp[1:8]) < 1e-6


def test_fft_table_with_empty_imaginary_column(tg_app: tg.Session) -> None:
    x, y = _signal()
    t = _table(tg_app, x=x, y=y, im=[None] * 64)
    _, amp = _spectrum(tg_app, table=t, real_col="y", imag_col="im")
    assert len(amp) == 64 and amp[8] == pytest.approx(32, abs=1e-6)


# ------------------------------------------------------------------ documented defaults


def _documented(app: tg.Session, method: str) -> Dict[str, Any]:
    params = app.describe_api(method)["params"]
    items = params if isinstance(params, list) else [dict(v, name=k) for k, v in params.items()]
    return {p["name"]: p.get("default") for p in items}


@pytest.mark.parametrize(
    "method, expected",
    [
        ("signal.fft", {"normalize": True, "shift": False}),
        ("signal.stft", {"window_size": 64, "overlap": None, "hop_size": None}),
        ("signal.fsd", {"gamma": 5.0, "k": 1.8, "smoothing": None}),
        ("curvemath.interpolate", {"method": "linear"}),
        ("stats.anova_oneway", {"posthoc": "holm"}),
        ("stats.nonparametric", {"test": "auto"}),
        ("analysis.fit_robust", {"method": "bisquare"}),
        ("analysis.fit_surface_3d", {"grid_side": 40}),
        ("analysis.analyze_peaks", {"profile": "Gauss", "baseline": "linear"}),
        ("analysis.batch_peaks", {"profile": "Gauss", "baseline": "linear"}),
    ],
)
def test_describe_api_defaults(tg_app: tg.Session, method: str, expected: Dict[str, Any]) -> None:
    doc = _documented(tg_app, method)
    assert {k: doc.get(k, "missing") for k in expected} == expected


def test_documented_defaults_are_what_the_server_does(tg_app: tg.Session) -> None:
    def volatile(r: Dict[str, Any]) -> str:
        return json.dumps(
            {k: v for k, v in r.items() if isinstance(v, (int, float, bool)) or k in ("test", "posthoc")},
            sort_keys=True,
        )

    t = _table(
        tg_app,
        a=[5.1, 4.9, 5.3, 5.0, 5.2, 4.8],
        b=[5.6, 5.9, 5.7, 6.1, 5.5, 5.8],
        c=[5.4, 5.2, 5.9, 5.5, 5.3, 5.6],
    )
    for method in ("stats.anova_oneway", "stats.nonparametric"):
        key = "posthoc" if method.endswith("oneway") else "test"
        omitted = tg_app.call(method, table=t.name, columns=["a", "b", "c"])
        given = tg_app.call(method, table=t.name, columns=["a", "b", "c"], **{key: _documented(tg_app, method)[key]})
        assert volatile(omitted) == volatile(given), method

    x, y = _signal()
    ft = _table(tg_app, x=x, y=y)
    doc = _documented(tg_app, "signal.fft")
    omitted = tg_app.call("signal.fft", table=ft.name, real_col="y")
    given = tg_app.call("signal.fft", table=ft.name, real_col="y", normalize=doc["normalize"], shift=doc["shift"])
    assert _columns(tg_app, omitted["table"]) == _columns(tg_app, given["table"])


# ------------------------------------------------------------------ femtosecond X steps


@pytest.mark.parametrize("step", [1e-15, 1e-16])
def test_tiny_x_steps_are_valid_data(tg_app: tg.Session, step: float) -> None:
    n = 40
    x = [i * step for i in range(n)]
    y = [math.sin(i / 5) for i in range(n)]
    _, g = _plot(tg_app, x, y)
    for method in ("linear", "spline"):
        r = tg_app.interpolate_curve(graph=g, curve=0, method=method, points=2 * n - 1)
        got = _output_y(tg_app, r["output_curve"])
        assert got[20] == pytest.approx(y[10], abs=1e-6)
    assert tg_app.fft_filter(graph=g, curve=0, cutoff=0.1 / step)["ok"]
    assert tg_app.differentiate_curve(graph=g, curve=0)["ok"]

    _, line = _plot(tg_app, x, [2.0 * i + 1 for i in range(n)])
    for method in ("theil_sen", "siegel"):
        assert tg_app.fit_robust(method, graph=line)["slope"] == pytest.approx(2 / step, rel=1e-6)
    fit = tg_app.fit_nonlinear(graph=line, model="Linear")["params"]
    assert (fit["A"], fit["B"]) == (pytest.approx(1, abs=1e-6), pytest.approx(2 / step, rel=1e-6))


def test_robust_slope_of_log_spaced_x_keeps_close_points(tg_app: tg.Session) -> None:
    """X from 1e-9 to 1e6: close points at the lower end are not duplicates of each other."""
    x = [10.0**k for k in range(-9, 7)]
    _, g = _plot(tg_app, x, [3 * v for v in x])
    assert tg_app.fit_robust("theil_sen", graph=g)["slope"] == pytest.approx(3, rel=1e-9)
    tg_app.attach_gadget(g, "differentiate", x_min=0.0, x_max=2e6)
    assert tg_app.query_gadget(g)["ok"]


def test_gadgets_on_femtosecond_data(tg_app: tg.Session) -> None:
    n = 40

    def value(step: float, kind: str) -> Dict[str, Any]:
        _, g = _plot(tg_app, [i * step for i in range(n)], [math.sin(i / 5) for i in range(n)])
        tg_app.attach_gadget(g, kind, x_min=10.5 * step, x_max=20.5 * step)
        return tg_app.query_gadget(g)

    # The same curve on a 1 s and on a 1 fs grid: Y readings agree, slopes scale with 1 / step.
    for kind, scale in (("interpolate", 0), ("differentiate", 1)):
        ref, got = value(1.0, kind), value(1e-15, kind)
        assert got["primary_metric"] * 1e-15**scale == pytest.approx(ref["primary_metric"], rel=1e-3)
    ref, got = value(1.0, "interpolate"), value(1e-15, "interpolate")
    assert got["secondary_metric"] * 1e-15 == pytest.approx(ref["secondary_metric"], rel=1e-3)
    ref, got = value(1.0, "integrate"), value(1e-15, "integrate")
    assert got["primary_metric"] / 1e-15 == pytest.approx(ref["primary_metric"], rel=1e-3)


def test_fft2d_axis_of_a_femtosecond_matrix(tg_app: tg.Session) -> None:
    n = 8
    data = [[math.sin(2 * math.pi * j / 4) for j in range(n)] for _ in range(n)]
    ends = []
    for step in (1.0, 1e-16):
        name = tg_app.call("matrix.create", rows=n, cols=n, data=data)["name"]
        end = (n - 1) * step
        tg_app.call("matrix.set_coordinates", matrix=name, x_min=0, x_max=end, y_min=0, y_max=end)
        ends.append(tg_app.call("matrix.fft2d", matrix=name, shift_center=True)["x_max"] * step)
    assert ends == pytest.approx([0.375, 0.375])

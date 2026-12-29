"""Regression tests for the signal / curve-math review (IIR cutoffs, FFT gaps, defaults, fs steps)."""

from __future__ import annotations

import json
import math
import random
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
    assert len(amp) == 64  # the step of the data is kept, the masked row interpolated
    assert amp[0] == pytest.approx(640, abs=1) and max(amp[1:4]) < 0.5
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
        omitted = tg_app.call(method, table=t.name, cols=["a", "b", "c"])
        given = tg_app.call(method, table=t.name, cols=["a", "b", "c"], **{key: _documented(tg_app, method)[key]})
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
        name = tg_app.call("matrix.create", rows=n, cols=n)["name"]
        tg_app.call("matrix.set_data", matrix=name, data=data)
        end = (n - 1) * step
        tg_app.call("matrix.set_coordinates", matrix=name, x_min=0, x_max=end, y_min=0, y_max=end)
        ends.append(tg_app.call("matrix.fft2d", matrix=name, shift_center=True)["x_max"] * step)
    assert ends == pytest.approx([0.375, 0.375])


# ------------------------------------------------------------------ gadgets: ranges and axes


def _logspace(lo: float, hi: float, n: int) -> List[float]:
    return [10 ** (lo + (hi - lo) * i / (n - 1)) for i in range(n)]


@pytest.mark.parametrize(
    ("lo", "hi", "ec50", "hill"),
    [(-1, 2, 3.0, 2.0), (-1, 2, 3.0, 1.0), (-9, -5, 1e-7, 1.0)],
)
def test_quick_sigmoidal_ec50_on_a_log_axis(tg_app: tg.Session, lo: float, hi: float, ec50: float, hill: float) -> None:
    x = _logspace(lo, hi, 13)
    _, g = _plot(tg_app, x, [100 / (1 + (ec50 / v) ** hill) for v in x])
    g.set_axis("x", scale="log10")
    r = tg_app.attach_gadget(g, "quick_sigmoidal", x_min=x[0], x_max=x[-1])
    assert r["primary_metric"] == pytest.approx(ec50, rel=1e-3), r["summary"]
    assert r["secondary_metric"] == pytest.approx(1, abs=1e-6)


def test_function_gadgets_use_every_point_of_the_x_range(tg_app: tg.Session) -> None:
    """The box is 84 % of the Y axis high by default: plateaus and crests lie outside it."""
    x = [i / 2 for i in range(201)]
    _, g = _plot(tg_app, x, [1 / (1 + math.exp(-(v - 50) / 3)) for v in x])
    r = tg_app.attach_gadget(g, "rise_time")
    assert r["primary_metric"] == pytest.approx(2 * math.log(9) * 3, rel=0.01), r["summary"]
    t = [i / 1000 for i in range(1000)]
    _, g = _plot(tg_app, t, [math.sin(2 * math.pi * 20 * v) for v in t])
    r = tg_app.attach_gadget(g, "fft", x_min=0, x_max=1, y_min=-0.8, y_max=0.8)
    assert max(r["primary_metric"], r["secondary_metric"]) == pytest.approx(20, rel=0.05)
    assert min(r["primary_metric"], r["secondary_metric"]) == pytest.approx(1, abs=0.02)


def test_gadget_numbers_do_not_depend_on_the_axes(tg_app: tg.Session) -> None:
    x = [1 + i / 2 for i in range(199)]
    y = [2 + 100 * math.exp(-((v - 50) ** 2) / 50) + 0.1 * v for v in x]
    seen: Dict[str, List[Any]] = {}
    for axes in ("linear", "reversed", "log", "right"):
        t = _table(tg_app, x=x, y=y, y2=[100 - 0.9 * v for v in x])
        g = tg_app.plot_xy(t, x_col="x", y_cols=["y2" if axes == "right" else "y"])
        curve = 0
        if axes == "reversed":
            g.set_axis("x", min=0, max=101, inverted=True)
        elif axes == "log":
            g.set_axis("x", scale="log10")
            g.set_axis("y", scale="log10")
        elif axes == "right":
            tg_app.call("plot.add_curve", graph=g.name, table=t.name, x_col="x", y_col="y", right_axis=True)
            curve = 1
        for kind in ("roi_stats", "integrate", "differentiate", "rise_time", "quick_peaks", "fft"):
            r = tg_app.attach_gadget(g, kind, x_min=20.2, x_max=80.7, curve=curve)
            seen.setdefault(kind, []).append((r["primary_metric"], r["secondary_metric"]))
        r = tg_app.attach_gadget(g, "delta_cursor", x1=20.2, x2=80.7, curve=curve)
        seen.setdefault("delta", []).append((r["dy"], r["area"]))
    for kind, values in seen.items():
        for v in values[1:]:
            assert v == pytest.approx(values[0], rel=1e-9), kind
    inside = [b for a, b in zip(x, y) if 20.2 <= a <= 80.7]
    assert seen["roi_stats"][0][0] == pytest.approx(sum(inside) / len(inside), rel=1e-9)
    assert seen["quick_peaks"][0] == (1, pytest.approx(50))
    assert seen["delta"][0][0] == pytest.approx(0.1 * 60.5, rel=1e-4)


def test_gadget_x_limits_alone_keep_every_point(tg_app: tg.Session) -> None:
    x = [i / 2 for i in range(201)]
    y = [100 * math.exp(-((v - 50) ** 2) / 50) + 2 for v in x]
    _, g = _plot(tg_app, x, y)
    r = tg_app.attach_gadget(g, "roi_stats", x_min=0, x_max=100)
    assert "201" in r["summary"], r["summary"]
    assert r["primary_metric"] == pytest.approx(sum(y) / len(y), rel=1e-9)
    inside = [b for a, b in zip(x, y) if 40 <= a <= 60]
    r = tg_app.set_gadget_roi(g, x_min=40, x_max=60)
    assert r["primary_metric"] == pytest.approx(sum(inside) / len(inside), rel=1e-9)
    # A given Y range still selects a box, and moving it in X keeps that Y range.
    r = tg_app.set_gadget_roi(g, x_min=40, x_max=60, y_min=0, y_max=50)
    box = [v for v in inside if v <= 50]
    assert r["primary_metric"] == pytest.approx(sum(box) / len(box), rel=1e-9)
    r = tg_app.set_gadget_roi(g, x_min=0, x_max=100)
    box = [v for v in y if v <= 50]
    assert r["primary_metric"] == pytest.approx(sum(box) / len(box), rel=1e-9)


def test_gadget_positions_that_are_not_given_are_kept(tg_app: tg.Session) -> None:
    x = [float(i) for i in range(11)]
    _, g = _plot(tg_app, x, [2 * v for v in x])
    # one X limit: the other one stays
    tg_app.attach_gadget(g, "roi_stats", x_min=1, x_max=9)
    assert tg_app.set_gadget_roi(g, x_min=5)["primary_metric"] == pytest.approx(14)
    r = tg_app.attach_gadget(g, "roi_stats", x_min=5)
    assert r["primary_metric"] > 10, r["summary"]
    # delta cursor: x1 stays when only x2 is given
    tg_app.attach_gadget(g, "delta_cursor", x1=2, x2=8)
    assert tg_app.set_gadget_roi(g, x2=5)["dx"] == pytest.approx(3)
    assert tg_app.query_gadget(g)["x1"] == pytest.approx(2)
    tg_app.attach_gadget(g, "delta_cursor", x1=2, x2=8)
    # vertical cursor: a call without x moves nothing
    tg_app.attach_gadget(g, "vertical_cursor", x=4)
    tg_app.set_gadget_roi(g)
    assert tg_app.query_gadget(g)["x"] == pytest.approx(4)


def test_cursors_show_no_value_outside_a_curve(tg_app: tg.Session) -> None:
    x = [i / 4 for i in range(41)]
    t = _table(tg_app, x=x, y=[3 * v + 1 for v in x], y2=[2 * v if v <= 5 else None for v in x])
    g = tg_app.plot_xy(t, x_col="x", y_cols=["y", "y2"])
    tg_app.attach_gadget(g, "vertical_cursor", x=9)
    values = tg_app.query_gadget(g)["values"]
    assert [v for v in values.values() if v is not None] == [pytest.approx(28)], values
    tg_app.set_gadget_roi(g, x=4)
    assert sorted(tg_app.query_gadget(g)["values"].values()) == [pytest.approx(8), pytest.approx(13)]
    r = tg_app.attach_gadget(g, "delta_cursor", x1=2, x2=9, curve=1)
    assert r["dy"] is None and r["slope"] is None, r
    q = tg_app.query_gadget(g)
    assert (q["y1"], q["y2"]) == (pytest.approx(4), None)
    r = tg_app.set_gadget_roi(g, x1=2, x2=5)
    assert (r["dy"], r["slope"]) == (pytest.approx(6), pytest.approx(2))


def test_matrix_gadgets_leave_empty_cells_out(tg_app: tg.Session) -> None:
    n = 21
    ax = [10 * i / (n - 1) for i in range(n)]

    def z(xv: float, yv: float) -> Optional[float]:
        d = (xv - 5) ** 2 + (yv - 5) ** 2
        return 1000 + 100 * math.exp(-d / 4) if d <= 16 else None

    cells = [[z(a, b) for a in ax] for b in ax]
    m = tg_app.create_matrix(values=cells, x_min=0, x_max=10, y_min=0, y_max=10)
    g = m.plot_heatmap()
    r = tg_app.attach_gadget(g, "image_profile", x=5, y=5)
    fwhm = 2 * math.sqrt(math.log(2) * 4)
    assert r["horizontal_fwhm"] == pytest.approx(fwhm, rel=0.02)
    assert r["vertical_fwhm"] == pytest.approx(fwhm, rel=0.02)
    q = tg_app.query_gadget(g, create_table=True)
    cols = _columns(tg_app, q["table"])
    numbers = [[v for v in c if isinstance(v, (int, float))] for c in cols]
    assert all(min(c) > 999 for c in (numbers[1], numbers[3])), "invented zeros in the profile"
    assert len(numbers[1]) == 17
    # 2D integral: the volume of the filled cells only, and a base plane that is not 0
    r = tg_app.attach_gadget(g, "integrate_2d", x_min=0, x_max=10, y_min=0, y_max=10)
    want = 0.0
    for i in range(n - 1):
        for j in range(n - 1):
            corners = [cells[i][j], cells[i][j + 1], cells[i + 1][j], cells[i + 1][j + 1]]
            if None not in corners:
                want += sum(corners) / 4 * 0.25
    assert r["primary_metric"] == pytest.approx(want, rel=0.05)
    assert r["secondary_metric"] is None, "the base plane needs the corners of the box"


# ------------------------------------------------------------------ fit curves, peaks, color bar


def _fit_curve_points(app: tg.Session, path: str) -> List[Tuple[float, float]]:
    """The points of the first function curve, as saved in the project."""
    app.save_project(path)
    with open(path, encoding="utf-8") as f:
        body = f.read().split("\nFunctionCurve\t", 1)[1]
    rows = body.split("<sampled_xy>\n", 1)[1].split("\n</sampled_xy>", 1)[0].splitlines()
    return [(float(r.split("\t")[0]), float(r.split("\t")[1])) for r in rows]


def test_fit_curve_on_a_log_axis_follows_the_function(tg_app: tg.Session, tmp_path: Any) -> None:
    tg_app.new_project(force=True)
    x = _logspace(-1, 3, 25)
    _, g = _plot(tg_app, x, [100 + 20 * math.log10(v / 0.1) for v in x])
    g.set_axis("x", scale="log10")
    tg_app.fit_nonlinear(graph=g, formula="A+B*log10(x)", param_names=["A", "B"], conf_band=True)
    path = str(tmp_path / "log.sciprj")
    first = _fit_curve_points(tg_app, path)
    tg_app.open_project(path, force=True)
    again = _fit_curve_points(tg_app, str(tmp_path / "again.sciprj"))
    for pts in (first, again):
        assert (pts[0][0], pts[-1][0]) == (pytest.approx(x[0]), pytest.approx(x[-1]))
        steps = [math.log10(b[0] / a[0]) for a, b in zip(pts, pts[1:])]
        assert max(steps) < 0.2, "a decade is drawn as one straight segment"
        want = [100 + 20 * math.log10(p[0] / 0.1) for p in pts]
        assert [p[1] for p in pts] == pytest.approx(want, rel=1e-6)


def test_fit_curve_on_a_linear_axis_keeps_even_steps(tg_app: tg.Session, tmp_path: Any) -> None:
    tg_app.new_project(force=True)
    x = [float(i) for i in range(1, 21)]
    _, g = _plot(tg_app, x, [3 * v + 1 for v in x])
    tg_app.fit_nonlinear(graph=g, formula="A+B*x", param_names=["A", "B"])
    pts = _fit_curve_points(tg_app, str(tmp_path / "lin.sciprj"))
    steps = [b[0] - a[0] for a, b in zip(pts, pts[1:])]
    assert max(steps) == pytest.approx(min(steps), rel=1e-6)


@pytest.mark.parametrize("profile", ["PseudoVoigt", "PearsonVII"])
def test_analyze_peaks_fits_the_shape(tg_app: tg.Session, profile: str) -> None:
    x = [38 + 0.02 * i for i in range(201)]
    _, g = _plot(tg_app, x, [50 + 3000 / (1 + ((v - 40) / 0.15) ** 2) for v in x])
    kw: Dict[str, Any] = {"graph": g, "curve": 0, "profile": profile, "peak_count": 1}
    r = tg_app.analyze_peaks(baseline="constant", **kw)
    p = r["peaks"][0]
    assert p["fwhm"] == pytest.approx(0.300, rel=0.01), p
    assert p["height"] == pytest.approx(3000, rel=0.01)
    assert p["shape_param"] == pytest.approx(1, abs=0.02)
    assert r["shape_fixed"] is False
    # a given shape stays fixed, and the result says so
    fixed = {"PseudoVoigt": {"voigt_mu": 0.5}, "PearsonVII": {"pearson_m": 2.0}}[profile]
    r = tg_app.analyze_peaks(baseline="constant", **kw, **fixed)
    assert r["peaks"][0]["shape_param"] == list(fixed.values())[0]
    assert r["shape_fixed"] is True


def _color_limits(app: tg.Session, graph: Any) -> Tuple[float, float]:
    layer = app.call("graph.inspect", graph=graph.name)["layers"][0]
    for v in layer.values():
        for d in v if isinstance(v, list) else [v]:
            if isinstance(d, dict) and "z_min" in d:
                return d["z_min"], d["z_max"]
    raise AssertionError(layer)


def test_batch_peaks_fits_the_shape(tg_app: tg.Session) -> None:
    x = [38 + 0.02 * i for i in range(201)]
    t = _table(tg_app, x=x, y=[50 + 3000 / (1 + ((v - 40) / 0.15) ** 2) for v in x])
    r = tg_app.batch_peaks(t, "x", ["y"], profile="PseudoVoigt", baseline="constant")
    fwhm = _columns(tg_app, r["table"])[4]
    assert fwhm[0] == pytest.approx(0.300, rel=0.01)


def test_robust_and_global_fits_follow_the_function_on_a_log_axis(tg_app: tg.Session, tmp_path: Any) -> None:
    x = _logspace(0, 3, 25)
    for fit in ("robust", "global"):
        tg_app.new_project(force=True)
        t = _table(tg_app, x=x, y=[5 + 2 * v for v in x], y2=[1 + 3 * v for v in x])
        g = tg_app.plot_xy(t, x_col="x", y_cols=["y", "y2"])
        g.set_axis("x", scale="log10")
        if fit == "robust":
            tg_app.fit_robust(graph=g, curve=0, method="huber")
        else:
            tg_app.fit_global(graph=g, formula="A+B*x", param_names=["A", "B"], shared_params=[])
        pts = _fit_curve_points(tg_app, str(tmp_path / f"{fit}.sciprj"))
        assert (pts[0][0], pts[-1][0]) == (pytest.approx(1), pytest.approx(1000))
        assert max(b[0] / a[0] for a, b in zip(pts, pts[1:])) < 1.1, fit
        assert [p[1] for p in pts] == pytest.approx([5 + 2 * p[0] for p in pts], rel=1e-3), fit


def test_colorbar_takes_one_limit(tg_app: tg.Session) -> None:
    m = tg_app.create_matrix(values=[[float(6 * r + c) for c in range(6)] for r in range(5)])
    g = m.plot_heatmap()

    assert _color_limits(tg_app, g) == (0, 29)
    g.set_colorbar(z_min=5)
    assert _color_limits(tg_app, g) == (5, 29)
    g.set_colorbar(z_max=20)
    assert _color_limits(tg_app, g) == (5, 20)
    with pytest.raises(tg.RpcError):
        g.set_colorbar(z_min=25)
    assert _color_limits(tg_app, g) == (5, 20)


def test_color_scatter_takes_one_limit(tg_app: tg.Session) -> None:
    t = _table(tg_app, x=[1, 2, 3, 4], y=[1, 2, 3, None], z=[10, 20, 30, 99])
    r = tg_app.call("plot.color_scatter", table=t.name, x="x", y="y", z="z", z_min=15)
    assert (r["z_min"], r["z_max"]) == (15, 30)
    r = tg_app.call("plot.color_scatter", table=t.name, x="x", y="y", z="z", z_max=25)
    assert (r["z_min"], r["z_max"]) == (10, 25)


# ------------------------------------------------------------------ round 5: noise, masks, units


def _noise(n: int, sigma: float, seed: int = 1) -> List[float]:
    rnd = random.Random(seed)
    return [rnd.gauss(0.0, sigma) for _ in range(n)]


def _peak(x: float, height: float, center: float, fwhm: float) -> float:
    return height * math.exp(-4 * math.log(2) * ((x - center) / fwhm) ** 2)


def _integrated(app: tg.Session, x: Sequence[float], y: Sequence[float], **kw: Any) -> Dict[str, Any]:
    app.new_project(force=True)
    _, g = _plot(app, x, y)
    r = app.analyze_peaks(graph=g, profile="Gauss", integrate=True, **kw)
    return app.table(r["integration_table"]).get_data_dict()


def test_peak_integration_does_not_collect_the_noise_of_the_baseline(tg_app: tg.Session) -> None:
    """R5-metamorphic-1: negative residuals were cut to 0, so every stretch of baseline added area."""
    true_area = 10 * 1.5 * math.sqrt(math.pi / (4 * math.log(2)))
    for x_max in (12, 50, 200):
        n = 20 * x_max + 1
        x = [0.05 * i for i in range(n)]
        y = [_peak(v, 10, 6, 1.5) + e for v, e in zip(x, _noise(n, 0.2))]
        for baseline in ("none", "constant"):
            t = _integrated(tg_app, x, y, peak_count=1, baseline=baseline)
            # 4 standard deviations of the sum of the noise
            tol = 4 * 0.2 * 0.05 * math.sqrt(n)
            assert t["IntegratedArea"][0] == pytest.approx(true_area, abs=tol), (x_max, baseline)
            assert t["Centroid"][0] == pytest.approx(6.0, abs=0.15), (x_max, baseline)


def test_peak_integration_shares_the_area_between_two_noisy_peaks(tg_app: tg.Session) -> None:
    n = 2001
    x = [0.05 * i for i in range(n)]
    y = [
        _peak(v, 10, 20, 1.5) + _peak(v, 5, 30, 1.5) + e for v, e in zip(x, _noise(n, 0.1, seed=2))
    ]
    for negative in (False, True):
        t = _integrated(
            tg_app, x, y, peak_count=2, baseline="none", allow_negative=negative
        )
        assert t["IntegratedArea"] == pytest.approx([15.967, 7.984], abs=0.7)
        assert t["AreaPercent"] == pytest.approx([66.7, 33.3], abs=2.0)
        assert t["Centroid"] == pytest.approx([20.0, 30.0], abs=0.15)


def test_peak_integration_leaves_out_a_dip_of_the_other_sign(tg_app: tg.Session) -> None:
    """An endothermic dip next to an exothermic peak is not part of the area of that peak."""
    x = [0.05 * i for i in range(801)]
    for sigma in (0.0, 0.1):
        y = [
            _peak(v, 10, 10, 1.5) - _peak(v, 6, 25, 1.5) + e
            for v, e in zip(x, _noise(len(x), sigma, seed=3))
        ]
        for negative in (False, True):
            t = _integrated(tg_app, x, y, peak_count=1, baseline="none", allow_negative=negative)
            assert t["IntegratedArea"][0] == pytest.approx(15.967, abs=0.01 if sigma == 0 else 0.7)
            assert t["Centroid"][0] == pytest.approx(10.0, abs=0.01 if sigma == 0 else 0.15)


def _wls(x: Sequence[float], y: Sequence[float], w: Sequence[float]) -> Tuple[float, float]:
    sw = sum(w)
    mx = sum(a * b for a, b in zip(w, x)) / sw
    my = sum(a * b for a, b in zip(w, y)) / sw
    slope = sum(c * (a - mx) * (b - my) for a, b, c in zip(x, y, w)) / sum(
        c * (a - mx) ** 2 for a, c in zip(x, w)
    )
    return slope, my - slope * mx


def test_statistical_weights_do_not_depend_on_the_unit_of_y(tg_app: tg.Session) -> None:
    """R5-metamorphic-2: every |Y| < 1 got the weight 1 when the largest |Y| was 1 or more."""
    x = [0.6 * i for i in range(25)]
    y = [20 * math.exp(-v / 3) * (1 + e) for v, e in zip(x, _noise(25, 0.05, seed=4))]
    slope, intercept = _wls(x, y, [1 / abs(v) for v in y])
    for k in (1.0, 0.1, 1e-3, 1e3):
        t = _table(tg_app, X=x, Y=[k * v for v in y])
        r = tg_app.fit_linear(table=t, x_col="X", y_col="Y", weighting="statistical")
        assert r["slope"] / k == pytest.approx(slope, rel=1e-6), k
        assert r["intercept"] / k == pytest.approx(intercept, rel=1e-6), k


def test_statistical_weight_of_zero_counts(tg_app: tg.Session) -> None:
    x = [float(i) for i in range(10)]
    counts = [0.0, 1.0, 0.0, 2.0, 5.0, 4.0, 9.0, 7.0, 12.0, 10.0]
    slope, intercept = _wls(x, counts, [1 / max(v, 1.0) for v in counts])
    for k in (1.0, 1e-3, 50.0):
        t = _table(tg_app, X=x, Y=[k * v for v in counts])
        r = tg_app.fit_linear(table=t, x_col="X", y_col="Y", weighting="statistical")
        assert r["slope"] / k == pytest.approx(slope, rel=1e-6), k
        assert r["intercept"] / k == pytest.approx(intercept, rel=1e-6), k


def test_masked_weight_or_error_cell_leaves_the_point_out(tg_app: tg.Session) -> None:
    """R5-metamorphic-3: a masked sigma was still used, while a blank one excluded the point."""
    x = [float(i + 1) for i in range(12)]
    y = [2 + 3 * v + e for v, e in zip(x, _noise(12, 0.5, seed=5))]
    y[5] = 60.0
    err = [0.5] * 12
    err[5] = 0.01

    def results(how: str) -> Dict[str, Tuple[Any, Any]]:
        rows = [i for i in range(12) if how != "delete" or i != 5]
        e: List[Optional[float]] = [None if how == "blank" and i == 5 else err[i] for i in rows]
        t = _table(tg_app, X=[x[i] for i in rows], Y=[y[i] for i in rows], F=[0.05] * len(rows), E=e)
        if how == "mask":
            t.mask_rows([5], col="E")
        out = {}
        for w in ("instrumental", "direct", "variance", "dataset"):
            r = tg_app.fit_linear(table=t, x_col="X", y_col="Y", weighting=w, weight_col="E")
            out[w] = (r["slope"], r["intercept"], r["n"])
            assert bool(r.get("notes")) == (how != "delete"), (w, how, r.get("notes"))
        r = tg_app.fit_york(t, "X", "Y", "F", "E")
        out["york"] = (r["slope"], r["intercept"])
        r = tg_app.fit_york(t, "X", "Y", "E", "F")
        out["york_x"] = (r["slope"], r["intercept"])
        r = tg_app.fit_polynomial(2, table=t, x_col="X", y_col="Y", weighting="instrumental", weight_col="E")
        out["poly"] = tuple(r["params"])
        assert bool(r.get("notes")) == (how != "delete"), (how, r.get("notes"))
        return out

    expected = results("delete")
    for how in ("blank", "mask"):
        got = results(how)
        for name, want in expected.items():
            assert got[name] == pytest.approx(want, rel=1e-6), (how, name)


def test_masked_colour_value_does_not_stretch_the_colour_scale(tg_app: tg.Session) -> None:
    for how in ("blank", "mask"):
        z = [10.0, 20.0, 999.0, 30.0]
        t = _table(tg_app, x=[1, 2, 3, 4], y=[1, 2, 3, 4], z=z[:2] + [None] + z[3:] if how == "blank" else z)
        if how == "mask":
            t.mask_rows([2], col="z")
        r = tg_app.call("plot.color_scatter", table=t.name, x="x", y="y", z="z")
        assert (r["z_min"], r["z_max"]) == (10, 30), how


def test_weibull_leaves_out_rows_without_a_status(tg_app: tg.Session) -> None:
    """R5-metamorphic-4: a blank or masked status turned a censored specimen into a failure."""
    times = [12.0, 15, 18, 20, 22, 25, 28, 30, 33, 40]
    status: List[Any] = [1, 1, 1, 0, 1, 1, 1, 0, 1, 0]
    words = {1: "Failure", 0: "Censored"}

    def fit(how: str, text: bool) -> Dict[str, Any]:
        n = 9 if how == "delete" else 10
        s = [words[v] if text else v for v in status[:n]]
        if how in ("blank", "unknown"):
            s[9] = None if how == "blank" else "n/a"
        t = tg_app.create_table(data={"X": times[:n], "E": s})
        if how == "mask":
            t.mask_rows([9], col="E")
        return tg_app.weibull(t, "X", censor_col="E", mle=True, plot=False)

    want = fit("delete", False)
    assert want["censored_count"] == 2
    for text in (False, True):
        for how in ("delete", "blank", "mask") + (("unknown",) if text else ()):
            got = fit(how, text)
            assert got["beta"] == pytest.approx(want["beta"], rel=1e-9), (how, text)
            assert got["eta"] == pytest.approx(want["eta"], rel=1e-9), (how, text)
            assert got["censored_count"] == 2
            assert len(got["notes"]) == len(want["notes"]) + (how != "delete"), (how, text)


def test_kaplan_meier_reads_the_status_words_of_the_weibull_analysis(tg_app: tg.Session) -> None:
    """'Failure'/'Censored' gave a flat curve S = 1 without a message."""
    times = [12.0, 15, 18, 20, 22, 25, 28, 30, 33, 40]
    status = [1, 1, 1, 0, 1, 1, 1, 0, 1, 0]

    def survival(failed: Any, censored: Any) -> Optional[List[Optional[float]]]:
        tg_app.new_project(force=True)
        data = {"X": times, "E": [failed if v else censored for v in status]}
        r = tg_app.kaplan_meier(tg_app.create_table(data=data, name="T"), "X", "E")
        if not r["ok"]:
            return None
        name = next(
            w["name"] for w in tg_app.list_windows() if w["type"] == "Table" and w["name"] != "T"
        )
        return _columns(tg_app, name)[1]

    want = survival(1, 0)
    assert want is not None and min(v for v in want if v is not None) < 0.5
    for failed, censored in (("Failure", "Censored"), ("failed", "suspended"), ("dead", "alive")):
        assert survival(failed, censored) == want, (failed, censored)
    # words it does not know: no curve rather than S = 1
    assert survival("broken", "run-out") is None


def test_fft_of_reversed_rows_keeps_the_phase(tg_app: tg.Session) -> None:
    """R5-metamorphic-5: evenly spaced X in descending order gave the phase of the reversed signal."""
    x = [0.1 * i for i in range(32)]
    y = [math.cos(2 * math.pi * 1.25 * v + 0.7) for v in x]
    for rows in (list(range(32)), list(range(31, -1, -1))):
        _, g = _plot(tg_app, [x[i] for i in rows], [y[i] for i in rows])
        r = tg_app.fft(graph=g, normalize=False, shift=False)
        cols = _columns(tg_app, r["table"])
        assert cols[0][4] == pytest.approx(1.25)
        assert cols[4][4] == pytest.approx(0.7, abs=1e-6), rows[0]


def test_wide_2d_gaussian_filter_has_the_requested_sigma(tg_app: tg.Session) -> None:
    """R5-formula-6: the kernel ended at 64 pixels, whatever sigma was asked for."""
    n = 201
    # A step along one axis: the smoothed step is the error function of the kernel.
    z = [[0.0 if c < n // 2 else 1.0 for c in range(n)] for _ in range(3)]
    for sigma in (5.0, 25.0, 40.0, 100.0):
        m = tg_app.create_matrix(rows=3, cols=n)
        m.set_data(z)
        m.filter2d("gaussian", sigma=sigma, in_place=True)
        row = m.get_data()[1]
        for d in (-60, -20, 0, 20, 60):
            want = 0.5 * (1 + math.erf((d + 0.5) / (sigma * math.sqrt(2))))
            assert row[n // 2 + d] == pytest.approx(want, abs=0.006), (sigma, d)


def test_wide_2d_median_filter_uses_the_requested_radius(tg_app: tg.Session) -> None:
    n = 129
    z = [[1.0 if abs(c - 64) <= 40 else 0.0 for c in range(n)] for _ in range(3)]
    m = tg_app.create_matrix(rows=3, cols=n)
    m.set_data(z)
    m.filter2d("median", radius=64, in_place=True)
    # Within 64 pixels of the centre 81 of 129 columns are 1, near column 0 41 of 65, near 20 61 of 85
    row = m.get_data()[1]
    assert row[64] == 1.0 and row[0] == 1.0 and row[20] == 1.0


def test_decimation_by_a_large_factor_does_not_alias(tg_app: tg.Session) -> None:
    """The anti-alias filter ended at 256 samples, too short for factors above 32."""
    n, factor = 20000, 200
    x = [float(i) for i in range(n)]
    f = 1.3 * 0.5 / factor  # above the new Nyquist frequency
    _, g = _plot(tg_app, x, [math.sin(2 * math.pi * f * v) for v in x])
    r = tg_app.decimate(graph=g, factor=factor, anti_alias=True)
    y = _output_y(tg_app, r["output_curve"])
    assert max(abs(v) for v in y[20:-20]) < 0.01


# ------------------------------------------------------------------ round 5: merged graphs, scripts


def _redraw(app: tg.Session, g: Any) -> Any:
    source = g.to_python_script(standalone=False)
    app.new_project(force=True)
    exec(compile(source, "<to_python>", "exec"), {"app": app})
    graphs = [w["name"] for w in app.list_windows() if w["type"] == "MultiLayer"]
    return app.graph(graphs[-1])


def test_merge_graphs_obeys_rows_or_cols_alone(tg_app: tg.Session) -> None:
    """R5-docexamples-1: a single argument was replaced by the default layout."""
    tg_app.new_project(force=True)
    t = _table(tg_app, x=[1.0, 2, 3], y=[1.0, 2, 3])
    graphs = [tg_app.plot_xy(t, x_col="x", y_cols=["y"]) for _ in range(5)]
    for n, kw, want in (
        (2, {}, (1, 2)),
        (2, {"cols": 1}, (2, 1)),
        (2, {"rows": 2}, (2, 1)),
        (3, {}, (1, 3)),
        (3, {"cols": 2}, (2, 2)),
        (3, {"rows": 3}, (3, 1)),
        (4, {}, (2, 2)),
        (4, {"cols": 1}, (4, 1)),
        (4, {"rows": 1}, (1, 4)),
        (4, {"cols": 3}, (2, 3)),
        (5, {"rows": 2}, (2, 3)),
        (4, {"rows": 1, "cols": 2}, (2, 2)),
    ):
        m = tg_app.merge_graphs(graphs[:n], **kw)
        info = m.info()
        assert (info["rows"], info["cols"]) == want, (n, kw)
        tg_app.close_window(m)


def test_python_script_keeps_the_page_size_in_px(tg_app: tg.Session) -> None:
    """R5-docexamples-2: a merged graph was redrawn on the default page."""

    def frames(g: Any) -> List[int]:
        layers = tg_app.call("graph.inspect", graph=g.name)["layers"]
        return [v for layer in layers for v in layer["canvas_rect_px"]]

    for size in ("merge2x1", "merge1x2", "merge_mm", (900, 500)):
        tg_app.new_project(force=True)
        t = _table(tg_app, x=[1.0, 2, 3], y=[1.0, 2, 3])
        g = tg_app.plot_xy(t, x_col="x", y_cols=["y"])
        if isinstance(size, tuple):
            g.set_page_size(*size, unit="px")
        else:
            other = tg_app.plot_xy(t, x_col="x", y_cols=["y"])
            kw = {"width_mm": 170.0} if size == "merge_mm" else {}
            g = tg_app.merge_graphs([g, other], cols=1 if size == "merge2x1" else 2, **kw)
        keys = ("page_width", "page_height", "page_unit")
        info, want = g.info(), frames(g)
        h = _redraw(tg_app, g)
        assert [h.info()[k] for k in keys] == [info[k] for k in keys], size
        assert frames(h) == pytest.approx(want, abs=3), size


def test_python_script_keeps_the_range_of_a_category_axis(tg_app: tg.Session) -> None:
    """R5-docexamples-3: set_category_labels came after set_axis and reset the range."""

    def ranges(g: Any) -> List[Any]:
        return [
            [layer["axes"][a][k] for a in ("x", "y") for k in ("min", "max")]
            for layer in g.info()["layers"]
        ]

    for style in ("bars", "line", "inset"):
        tg_app.new_project(force=True)
        t = tg_app.create_table(data={"s": list("ABCDEFGH"), "b": [3, 5, 4, 6, 7, 5, 8, 2]})
        if style == "line":
            g = tg_app.plot_xy(t, "s", ["b"], style="line_symbol")
        else:
            g = tg_app.plot_bars(t, "s", ["b"])
        if style == "inset":
            g.add_inset(x_min=2, x_max=6, y_min=2, y_max=7)
        else:
            g.set_axis("x", lim=(0.5, 4.5))
        want = ranges(g)
        labels = g.info()["layers"][0]["axes"]["x"].get("categories")
        h = _redraw(tg_app, g)
        for a, b in zip(ranges(h), want):
            assert a == pytest.approx(b), style
        assert h.info()["layers"][0]["axes"]["x"].get("categories") == labels

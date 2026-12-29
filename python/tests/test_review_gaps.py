"""Data with gaps (masked rows, missing rows, a pause of the logger) in the frequency analyses."""

from __future__ import annotations

import math
import warnings
from typing import Any, Callable, Dict, List, Sequence, Tuple

import pytest

import torigraph as tg

N, FS = 1000, 1000.0


def _quiet(call: Callable[..., Dict[str, Any]], **kw: Any) -> Tuple[Dict[str, Any], str]:
    with warnings.catch_warnings(record=True):
        warnings.simplefilter("always")
        r = call(**kw)
    return r, " ".join(r.get("warnings", []))


def _filled(said: str) -> bool:
    return "1 gap(s) in X" in said or "途切れ 1 か所" in said


def _columns(app: tg.Session, name: str) -> List[List[float]]:
    t = app.table(name)
    return [t.get_column(c.get("name") or c.get("label")) for c in t.info()["columns"]]


def _peak(f: Sequence[float], a: Sequence[float], top: float = 1e99) -> Tuple[float, float]:
    best = max((i for i in range(len(f)) if 2 < f[i] < top), key=lambda i: a[i])
    return f[best], a[best]


def _tone(app: tg.Session, x: Sequence[float], hz: float) -> Any:
    return app.create_table(data={"x": list(x), "y": [math.sin(2 * math.pi * hz * v) for v in x]})


def _masked(app: tg.Session, how: str) -> Any:
    x = [i / FS for i in range(N)]
    if how == "missing":
        return _tone(app, x[:300] + x[750:], 300.0)
    t = _tone(app, x, 300.0)
    t.mask_rows(list(range(300, 750)))
    return t


@pytest.mark.parametrize("how", ["masked", "missing"])
def test_tone_stays_at_its_frequency(tg_app: tg.Session, how: str) -> None:
    t = _masked(tg_app, how)
    g = tg_app.plot_xy(t, x_col="x", y_cols=["y"])
    for source in ({"table": t, "x_col": "x", "y_col": "y"}, {"graph": g, "curve": 0}):
        r, said = _quiet(tg_app.welch_psd, **source)
        f, p = _columns(tg_app, r["table"])[:2]
        assert _peak(f, p)[0] == pytest.approx(300, abs=5) and max(f) == pytest.approx(500)
        assert _filled(said), r
    for source in ({"table": t, "x_col": "x", "real_col": "y"}, {"graph": g, "curve": 0}):
        r, said = _quiet(tg_app.fft, **source)
        cols = _columns(tg_app, r["table"])
        assert len(cols[0]) == N
        assert _peak(cols[0], cols[3], 500)[0] == pytest.approx(300, abs=1.5)
        assert _filled(said), r
    # the interval given by the caller is that of the data
    r, _ = _quiet(tg_app.fft, graph=g, curve=0, sampling=1 / FS)
    cols = _columns(tg_app, r["table"])
    assert _peak(cols[0], cols[3], 500)[0] == pytest.approx(300, abs=1.5)


def test_one_masked_row_keeps_the_amplitude(tg_app: tg.Session) -> None:
    """A step stretched by 0.1 % interpolated between all points: 300 Hz at 0.74 of its height."""
    t = _tone(tg_app, [i / FS for i in range(N)], 300.0)
    t.mask_rows([400])
    r, _ = _quiet(tg_app.fft, table=t, x_col="x", real_col="y", normalize=False)
    cols = _columns(tg_app, r["table"])
    assert _peak(cols[0], cols[3], 500) == (pytest.approx(300), pytest.approx(N / 2, rel=0.01))


def test_pause_of_the_logger(tg_app: tg.Session) -> None:
    x = [i / FS for i in range(500)] + [9.5 + i / FS for i in range(500)]
    t = _tone(tg_app, x, 200.0)
    r, _ = _quiet(tg_app.fft, table=t, x_col="x", real_col="y")
    cols = _columns(tg_app, r["table"])
    assert _peak(cols[0], cols[3], 500)[0] == pytest.approx(200, abs=2)
    # too long to be filled: the user is told that the frequencies are folded
    t = _tone(tg_app, x[:500] + [v + 1e4 for v in x[:500]], 200.0)
    r, said = _quiet(tg_app.fft, table=t, x_col="x", real_col="y")
    assert len(_columns(tg_app, r["table"])[0]) == N and ("lower values" in said or "誤った値" in said), r


@pytest.mark.parametrize("name", ["iir_filter", "fft_filter"])
def test_low_pass_across_a_masked_stretch(tg_app: tg.Session, name: str) -> None:
    x = [i / FS for i in range(N)]
    slow = [math.sin(2 * math.pi * 5 * v) for v in x]
    fast = [0.5 * math.sin(2 * math.pi * 450 * v) for v in x]
    t = tg_app.create_table(data={"x": x, "y": [a + b for a, b in zip(slow, fast)]})
    t.mask_rows(list(range(300, 850)))
    g = tg_app.plot_xy(t, x_col="x", y_cols=["y"])
    r, said = _quiet(getattr(tg_app, name), graph=g, curve=0, cutoff=60)
    table = r["output_curve"].rsplit("_", 1)[0]
    xs, ys = _columns(tg_app, table)[:2]
    assert len(xs) == N and _filled(said), r
    err = [y - math.sin(2 * math.pi * 5 * v) for v, y in zip(xs, ys) if 0.05 < v < 0.25]
    assert math.sqrt(sum(e * e for e in err) / len(err)) < 0.02


def test_other_analyses_keep_the_step(tg_app: tg.Session) -> None:
    t = _masked(tg_app, "masked")
    g = tg_app.plot_xy(t, x_col="x", y_cols=["y"])
    r, said = _quiet(tg_app.decimate, graph=g, curve=0, factor=2)
    xs = _columns(tg_app, r["output_curve"].rsplit("_", 1)[0])[0]
    assert xs[1] - xs[0] == pytest.approx(0.002) and _filled(said), r


def test_data_without_gaps_as_before(tg_app: tg.Session) -> None:
    """Even, jittered, random and logarithmic X: one grid point per sample, no message."""
    n = 400
    even = [0.1 * i for i in range(n)]
    jitter = [0.1 * i + 0.02 * math.sin(7.3 * i) for i in range(n)]
    scattered = sorted(40 * ((i * 0.6180339887) % 1) ** 1.5 for i in range(n))
    random_like = [sum(-math.log(((k * 0.7548776662 + 0.1) % 1) or 0.5) for k in range(i)) for i in range(n)]
    logarithmic = [10 ** (i / 100) for i in range(n)]
    for x in (even, jitter, scattered, random_like, logarithmic):
        t = _tone(tg_app, x, 0.7)
        r, said = _quiet(tg_app.fft, table=t, x_col="x", real_col="y")
        f = _columns(tg_app, r["table"])[0]
        assert len(f) == n and f[1] == pytest.approx((n - 1) / n / (x[-1] - x[0])) and not said, said

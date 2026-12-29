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


def _new_graph(app: tg.Session, before: List[Dict[str, Any]]) -> Dict[str, Any]:
    old = {w["name"] for w in before}
    new = [w["name"] for w in app.list_windows() if w["type"] == "MultiLayer" and w["name"] not in old]
    return app.graph(new[-1]).info()["layers"][0]["axes"]


@pytest.mark.parametrize(
    "unit, freq", [("", "Hz"), ("s", "Hz"), ("ms", "kHz"), ("min", "1/min"), ("nm", "1/nm"), ("date", "1/d")]
)
def test_frequencies_name_the_unit_of_x(tg_app: tg.Session, unit: str, freq: str) -> None:
    t, g = _signal(tg_app, unit)
    calls = {
        "fft": lambda: tg_app.fft(graph=g, curve=0),
        "fft of the table": lambda: tg_app.fft(table=t, real_col="y"),
        "psd": lambda: tg_app.welch_psd(graph=g, curve=0, segment_len=32),
        "coherence": lambda: tg_app.coherence(graph=g, curve_a=0, curve_b=1, segment_len=32),
        "stft": lambda: tg_app.stft(graph=g, curve=0, window_size=32),
    }
    for name, run in calls.items():
        before = tg_app.list_windows()
        r = run()
        axis = _new_graph(tg_app, before)["y" if name == "stft" else "x"]
        assert axis["title"].endswith(f"({freq})"), name
        assert r["frequency_unit"] == freq, name
        if name != "stft":
            column = tg_app.table(r["table"]).info()["columns"][0]
            assert (column.get("units") or "Hz") == freq, name
            assert ("Hz" not in column["name"]) or freq == "Hz", name
        if name.startswith("fft"):
            step = tg_app.table(r["table"]).get_column(0)[1]
            assert step == pytest.approx(1 / 64, rel=1e-6), name
    assert tg_app.envelope(graph=g, curve=0)["frequency_unit"] == freq
    assert tg_app.fft_filter(graph=g, curve=0, cutoff=0.2)["frequency_unit"] == freq
    assert tg_app.iir_filter(graph=g, curve=0, cutoff=0.2)["frequency_unit"] == freq
    with pytest.raises(tg.RpcError) as err:
        tg_app.iir_filter(graph=g, curve=0, cutoff=5.0)
    assert f"cutoff 5 {freq} is outside" in str(err.value) and f"0.999998 {freq} that" in str(err.value)
    for r in (tg_app.attach_gadget(g, "fft", curve=0), tg_app.set_gadget_roi(g), tg_app.query_gadget(g)):
        assert r["frequency_unit"] == freq
        assert f" {freq}\n" in r["summary"]
        assert r["primary_metric"] == pytest.approx(0.1, rel=0.1)
    tg_app.clear_gadgets(g)


def test_fft_with_an_interval_in_seconds_is_in_hz(tg_app: tg.Session) -> None:
    _, g = _signal(tg_app, "ms")
    r = tg_app.fft(graph=g, curve=0, sampling=0.0005)
    assert r["frequency_unit"] == "Hz"
    assert tg_app.table(r["table"]).get_column(0)[1] == pytest.approx(1000 / 64)
    # the interval of the data itself, given explicitly
    assert tg_app.fft(graph=g, curve=0, sampling=0.5)["frequency_unit"] == "kHz"


@pytest.mark.parametrize("unit, back", [("", "s"), ("ms", "ms"), ("nm", "nm"), ("date", "d")])
def test_inverse_fft_returns_to_the_unit_of_x(tg_app: tg.Session, unit: str, back: str) -> None:
    _, g = _signal(tg_app, unit)
    spectrum = tg_app.fft(graph=g, curve=0)["table"]
    r = tg_app.fft(table=spectrum, real_col=1, imag_col=2, inverse=True)
    assert r["time_unit"] == back
    assert "frequency_unit" not in r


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


def _metrics(app: tg.Session, table: str) -> Dict[str, Any]:
    t = app.table(table)
    return dict(zip(t.get_column(0), t.get_column(1)))


@pytest.mark.parametrize("falling", [False, True])
def test_rise_time_without_an_edge_is_null(tg_app: tg.Session, falling: bool) -> None:
    x = [0.1 * i for i in range(101)]
    y = [min(10.0, max(0.0, i - 45.0)) for i in range(101)]
    if falling:
        y = [10 - v for v in y]
    g = tg_app.plot_xy(tg_app.create_table(data={"x": x, "y": y}), "x", ["y"])
    tg_app.attach_gadget(g, "rise_time")
    r = tg_app.query_gadget(g, create_table=True)
    values = _metrics(tg_app, r["table"])
    found, missing = ("secondary_metric", "primary_metric") if falling else ("primary_metric", "secondary_metric")
    assert r[found] == pytest.approx(0.8)
    assert r[missing] is None
    assert values["Rise_Time_10_90" if falling else "Fall_Time_90_10"] is None


@pytest.mark.parametrize("falling", [False, True])
def test_quick_sigmoidal_names_the_plateaus(tg_app: tg.Session, falling: bool) -> None:
    x = [0.1 * i for i in range(61)]
    y = [5 + 95 / (1 + math.exp((v - 3) / (0.4 if falling else -0.4))) for v in x]
    g = tg_app.plot_xy(tg_app.create_table(data={"x": x, "y": y}), "x", ["y"])
    tg_app.attach_gadget(g, "quick_sigmoidal")
    values = _metrics(tg_app, tg_app.query_gadget(g, create_table=True)["table"])
    assert values["A1_Top" if falling else "A2_Top"] == pytest.approx(100, abs=0.1)
    assert values["A2_Bottom" if falling else "A1_Bottom"] == pytest.approx(5, abs=0.1)

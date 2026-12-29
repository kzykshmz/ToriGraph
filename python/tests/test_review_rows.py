"""Regression tests for reviewed defects in analyses of curves and worksheets (smoothing,
interpolation, envelope)."""

from __future__ import annotations

import math

import pytest

pytestmark = pytest.mark.app


def _table(app, **cols):
    return app.create_table(data={k: [float(v) for v in vals] for k, vals in cols.items()})


def _curve(app, title):
    table = app.table(title.rsplit("_", 1)[0])
    return table.get_column(0), table.get_column(1)


def test_fft_smoothing_does_not_depend_on_the_first_step(tg_app):
    n = 40
    y = [math.sin(i / 6) + 0.3 * math.cos(2.5 * i) for i in range(n)]
    results = []
    for x in ([i // 2 for i in range(n)], [0, 1e-3] + list(range(2, n)), list(range(n))):
        t = _table(tg_app, X=x, Y=y)
        res = tg_app.smooth("fft", table=t, x_col="X", y_col="Y", window=5)
        results.append(_curve(tg_app, res["output_curve"])[1])
    even = results[2]
    assert max(abs(a - b) for a, b in zip(even, y)) > 0.2  # the fast part is gone
    assert max(abs(v - math.sin(i / 6)) for i, v in enumerate(even) if 5 <= i < 35) < 0.25
    assert results[0] == pytest.approx(even, abs=1e-9)
    assert results[1] == pytest.approx(even, abs=1e-9)


@pytest.mark.parametrize("method", ["linear", "cubic", "akima"])
def test_interpolation_next_to_a_repeated_x_makes_no_plateau(tg_app, method):
    x = [0, 0, 1, 2, 3, 4, 5, 6, 7, 7]
    t = _table(tg_app, X=x, Y=[10 * v for v in x])
    g = tg_app.plot_xy(t, "X", ["Y"])
    res = tg_app.interpolate_curve(graph=g, curve=0, method=method, x_min=0.5, x_max=6.5, points=12)
    xs, ys = _curve(tg_app, res["output_curve"])
    assert ys == pytest.approx([10 * v for v in xs], abs=1e-6)
    assert (xs[0], xs[-1]) == pytest.approx((1, 6))
    assert "repeated" in " ".join(res["warnings"])
    res = tg_app.interpolate_curve(graph=g, curve=0, method=method, x_min=1.5, x_max=5.5, points=12)
    xs, _ = _curve(tg_app, res["output_curve"])
    assert (xs[0], xs[-1]) == pytest.approx((1.5, 5.5))
    assert not res.get("warnings")


@pytest.mark.parametrize("offset", [0, 165])
def test_hilbert_envelope_of_a_signal_with_an_offset(tg_app, offset):
    x = [0.01 * i for i in range(2000)]
    amp = [135 * (1 + 0.3 * math.sin(math.pi * v / 10)) for v in x]
    t = _table(tg_app, X=x, Y=[offset + a * math.sin(2 * math.pi * v) for a, v in zip(amp, x)])
    g = tg_app.plot_xy(t, "X", ["Y"], style="line")
    before = {w["name"] for w in tg_app.list_windows()}
    tg_app.envelope(graph=g, curve=0, plot_lower=True)
    (name,) = [w["name"] for w in tg_app.list_windows() if w["name"] not in before]
    sheet = tg_app.table(name)
    names = [c["name"] for c in sheet.info()["columns"]]
    assert names[1:] == ["UpperEnvelope", "LowerEnvelope", "HilbertImag", "InstPhaseRad", "InstFreqHz"]
    upper, lower, freq = sheet.get_column(1), sheet.get_column(2), sheet.get_column(5)
    for i in range(200, 1800):
        assert upper[i] == pytest.approx(offset + amp[i], abs=1.5)
        assert lower[i] == pytest.approx(offset - amp[i], abs=1.5)
        assert freq[i] == pytest.approx(1, abs=0.05)


def test_xlsx_import_decodes_carriage_returns(tg_app, tmp_path):
    openpyxl = pytest.importorskip("openpyxl")
    wb = openpyxl.Workbook()
    ws = wb.active
    ws.append(["Load_x000D_\n(N)", "Note"])
    ws.append([1, "a_x000D_\nb"])
    ws.append([2, "c_x000D_"])
    ws.append([3, "x_x005F_x000D_y_x0041_ _x00zz_"])
    path = tmp_path / "cr.xlsx"
    wb.save(path)
    before = {w["name"] for w in tg_app.list_windows()}
    tg_app.import_xlsx(path)
    (name,) = [w["name"] for w in tg_app.list_windows() if w["name"] not in before]
    table = tg_app.table(name)
    assert "_x000D_" not in str(table.info()["columns"])
    assert table.get_column(1) == ["a\nb", "c", "x_x000D_yA _x00zz_"]

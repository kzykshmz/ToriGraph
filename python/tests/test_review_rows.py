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

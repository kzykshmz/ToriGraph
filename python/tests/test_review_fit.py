"""Regression tests for reviewed defects in curve fitting (piecewise, bounded, quantile,
implicit ODR and surface fits, model comparison)."""

from __future__ import annotations

import math
import random

import pytest

import torigraph as tg

pytestmark = pytest.mark.app


def _table(app, **cols):
    return app.create_table(data={k: [float(v) for v in vals] for k, vals in cols.items()}).name


def _piecewise(app, knots, noise=0.0):
    rng = random.Random(3)
    x = [0.1 * i for i in range(101)]
    y = [1 + v + 3 * max(0.0, v - knots[0]) - 6 * max(0.0, v - knots[1]) + rng.gauss(0, 1) * noise for v in x]
    t = _table(app, X=x, Y=y)
    return app.fit_piecewise(segments=3, table=t, x_col="X", y_col="Y", annotate=False)


@pytest.mark.parametrize("knots", [(4.95, 5.13), (5, 5.4), (0.3, 5), (3, 9.65), (3, 9.75), (3, 7)])
def test_piecewise_three_segments_refines_close_and_edge_knots(tg_app, knots):
    res = _piecewise(tg_app, knots)
    assert res["converged"], res
    assert res["breakpoints_x"] == pytest.approx(list(knots), abs=1e-4)
    assert res["slopes"] == pytest.approx([1, 4, -2], abs=1e-3)


def test_piecewise_three_segments_refines_noisy_close_knots(tg_app):
    res = _piecewise(tg_app, (4.9, 5.2), noise=0.01)
    assert res["breakpoints_x"] == pytest.approx([4.9, 5.2], abs=0.03)

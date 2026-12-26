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


def _line(noise=0.1):
    rng = random.Random(5)
    x = [0.5 * i for i in range(21)]
    return x, [2 + 3 * v + noise * rng.gauss(0, 1) for v in x]


def _fit_line(app, t, bounds, b0, **kw):
    return app.fit_nonlinear(
        formula="a+b*x",
        param_names=["a", "b"],
        bounds={"b": bounds},
        init_params={"a": 0, "b": b0},
        table=t,
        x_col="X",
        y_col="Y",
        plot_curve=False,
        **kw,
    )


@pytest.mark.parametrize("b0", [1, 0, 1.01, 5])
@pytest.mark.parametrize("algorithm", ["", "lm_unscaled", "simplex"])
def test_two_sided_bound_does_not_trap_the_fit(tg_app, b0, algorithm):
    x, y = _line()
    t = _table(tg_app, X=x, Y=y)
    free = tg_app.fit_linear(table=t, x_col="X", y_col="Y", plot_curve=False)
    res = _fit_line(tg_app, t, [1, 5], b0, algorithm=algorithm)
    assert res["converged"], res
    assert res["params"]["b"] == pytest.approx(free["slope"], abs=1e-4)
    assert res["params"]["a"] == pytest.approx(free["intercept"], abs=1e-3)
    assert not res.get("notes")


def test_active_bound_is_still_reported(tg_app):
    x, y = _line()
    t = _table(tg_app, X=x, Y=y)
    for bounds, want in (([1, 2.5], 2.5), ([3.5, 5], 3.5)):
        res = _fit_line(tg_app, t, bounds, 4 if want > 3 else 1)
        assert res["converged"], res
        assert res["params"]["b"] == want
        assert len(res["notes"]) == 1


@pytest.mark.parametrize("algorithm", ["", "simplex"])
def test_wide_box_does_not_snap_an_interior_value_to_the_bound(tg_app, algorithm):
    x, y = _line()
    t = _table(tg_app, X=x, Y=y)
    free = tg_app.fit_linear(table=t, x_col="X", y_col="Y", plot_curve=False)
    res = _fit_line(tg_app, t, [0, 1e7], 1, algorithm=algorithm, max_iter=2000)
    assert res["params"]["b"] == pytest.approx(free["slope"], abs=1e-3)


@pytest.mark.parametrize("bounds", [[1, 2.2], [1, 2.57], [1.5, 2.5], [1.54, 2.57]])
def test_bounded_decay_time_is_found_inside_the_box(tg_app, bounds):
    rng = random.Random(7)
    x = [0.2 * i for i in range(41)]
    y = [1 + 5 * math.exp(-v / 2) + 0.05 * rng.gauss(0, 1) for v in x]
    t = _table(tg_app, X=x, Y=y)
    kw = dict(table=t, x_col="X", y_col="Y", plot_curve=False)
    free = tg_app.fit_nonlinear("ExpDec1", **kw)
    res = tg_app.fit_nonlinear("ExpDec1", bounds={"t": bounds}, **kw)
    assert res["converged"], res
    assert res["rss"] == pytest.approx(free["rss"], rel=1e-6)
    assert res["params"]["t"] == pytest.approx(free["params"]["t"], abs=1e-3)


def test_wide_box_keeps_the_start_value(tg_app):
    # [0, 1e6] is a common way to say "positive"; the fit must not start at 1e-4 * 1e6.
    x = [0.1 * i for i in range(101)]
    y = [1 + 20 * math.exp(-((v - 5) ** 2) / 2 / 0.8**2) for v in x]
    t = _table(tg_app, X=x, Y=y)
    kw = dict(table=t, x_col="X", y_col="Y", plot_curve=False)
    res = tg_app.fit_nonlinear("GaussAmp", bounds={"xc": [0, 1e6], "w": [0, 1e6]}, **kw)
    assert res["converged"], res
    assert res["params"]["xc"] == pytest.approx(5, abs=1e-5)
    assert abs(res["params"]["w"]) == pytest.approx(0.8, abs=1e-5)


def test_bounded_offset_of_a_gauss_peak(tg_app):
    x = [0.1 * i for i in range(101)]
    y = [1 + 20 * math.exp(-((v - 5) ** 2) / 2 / 0.8**2) for v in x]
    t = _table(tg_app, X=x, Y=y)
    res = tg_app.fit_nonlinear(
        "GaussAmp",
        bounds={"y0": [0, 2]},
        init_params={"y0": 0, "A": 15, "xc": 4.6, "w": 1.2},
        table=t,
        x_col="X",
        y_col="Y",
        plot_curve=False,
    )
    assert res["converged"], res
    assert res["params"]["y0"] == pytest.approx(1, abs=1e-5)
    assert res["params"]["A"] == pytest.approx(20, abs=1e-4)


@pytest.mark.parametrize("tau", [0.005, 0.01, 0.5, 0.995])
def test_quantile_fit_uses_the_requested_tau(tg_app, tau):
    rng = random.Random(4)
    x = [0.0125 * i for i in range(800)]
    y = [1 + 0.5 * v + rng.gauss(0, 1) for v in x]
    t = _table(tg_app, X=x, Y=y)
    res = tg_app.fit_quantile(tau=tau, table=t, x_col="X", y_col="Y")
    below = sum(b < res["intercept"] + res["slope"] * a - 1e-3 for a, b in zip(x, y))
    # Optimum of the check loss: (points below) <= n * tau <= (points below + on the line).
    assert below <= 800 * tau + 1e-9
    assert 800 * tau - below <= 2 + 1e-9
    report = tg_app.table(res["table"]).get_data_dict()
    assert any(isinstance(v, float) and v == pytest.approx(tau) for col in report.values() for v in col)


def _ellipse(app):
    ct, st = math.cos(0.6), math.sin(0.6)
    th = [6.2 * i / 39 for i in range(40)]
    x = [3 + 4 * math.cos(v) * ct - 1.5 * math.sin(v) * st for v in th]
    y = [5 + 4 * math.cos(v) * st + 1.5 * math.sin(v) * ct for v in th]
    return _table(app, X=x, Y=y)


def test_implicit_odr_reports_an_exhausted_iteration_budget(tg_app):
    t = _ellipse(tg_app)
    kw = dict(table=t, x_col="X", y_col="Y", model="ellipse")
    for max_iter in (1, 3):
        res = tg_app.fit_implicit_odr(max_iter=max_iter, **kw)
        assert res["converged"] is False
        assert res["convergence_message"]
    res = tg_app.fit_implicit_odr(**kw)
    assert res["converged"] is True
    assert res["convergence_message"] == ""
    assert res["params"]["a"] == pytest.approx(4, abs=1e-6)


def test_surface_fit_errors_do_not_depend_on_the_units(tg_app):
    rng = random.Random(5)
    pts = [(-3 + 6 * i / 14, -3 + 6 * j / 14) for i in range(15) for j in range(15)]
    z = [1 + 2 * a - 3 * b + 0.5 * a * a + 0.2 * a * b - 0.7 * b * b + 0.05 * rng.gauss(0, 1) for a, b in pts]
    power = {"z0": 0, "a": 1, "b": 1, "c": 2, "d": 2, "e": 2}
    ref = None
    for scale in (1.0, 1e-3, 1e-5, 1e-6, 1e6):
        t = _table(tg_app, X=[a * scale for a, _ in pts], Y=[b * scale for _, b in pts], Z=z)
        res = tg_app.fit_surface_3d(table=t, x_col="X", y_col="Y", z_col="Z", model="poly2d")
        assert res["converged"], res
        assert all(v is not None for v in res["errors"].values()), (scale, res["errors"])
        se = {k: v * scale ** power[k] for k, v in res["errors"].items()}
        if ref is None:
            ref = se
        assert se == pytest.approx(ref, rel=1e-4), scale


def test_compare_models_never_drops_a_requested_model(tg_app):
    x, y = _line()
    t = _table(tg_app, X=x, Y=y)
    kw = dict(table=t, x_col="X", y_col="Y")
    for models in (["Poly0", "Linear"], ["NoSuchModel", "Linear"], ["Poly-3", "Linear"]):
        with pytest.raises(tg.ToriGraphError) as err:
            tg_app.compare_models(models=models, **kw)
        assert models[0] in str(err.value)
    for models in (["Linear"], ["Linear", "Poly2"]):
        res = tg_app.compare_models(models=models, **kw)
        assert sorted(r["Model"] for r in res["comparison"]["data"]) == sorted(models)

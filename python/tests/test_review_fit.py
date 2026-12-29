"""Regression tests for reviewed defects in curve fitting (piecewise, bounded, quantile,
implicit ODR and surface fits, model comparison)."""

from __future__ import annotations

import math
import random
import re
import time
from fractions import Fraction
from pathlib import Path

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
    # a start that needs more than 3 steps (the start values found from the data do not)
    start = {"xc": 3, "yc": 5, "a": 3.4, "b": 2.6, "theta": 0.1}
    for max_iter in (1, 3):
        res = tg_app.fit_implicit_odr(max_iter=max_iter, initial_values=start, **kw)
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


@pytest.mark.parametrize("width", [10, 100, 1000])
@pytest.mark.parametrize("a0", [1e-9, 1e-8, 1e-7, 1e-6, 1e-5])
def test_bounded_fit_started_next_to_the_bound(tg_app, width, a0):
    # The step of the numerical derivative followed the start value 1e-8 and drowned in the
    # rounding of y, so the fit "converged" at the bound a = 0.
    x = [0.25 * i for i in range(41)]
    kw = dict(x_col="X", y_col="Y", plot_curve=False)
    line = _table(tg_app, X=x, Y=[2 + 3 * v for v in x])
    quad = _table(tg_app, X=x, Y=[4 + 1.5 * v + 0.75 * v * v for v in x])
    box = [0, width]
    for b0 in (1, 2, 5):
        res = tg_app.fit_nonlinear(
            formula="a+b*x",
            param_names=["a", "b"],
            bounds={"a": box, "b": box},
            init_params={"a": a0, "b": b0},
            table=line,
            **kw,
        )
        assert res["converged"], res
        assert [res["params"][p] for p in "ab"] == pytest.approx([2, 3], abs=1e-4)
        res = tg_app.fit_nonlinear(
            formula="a+b*x+c*x^2",
            param_names=["a", "b", "c"],
            bounds={p: box for p in "abc"},
            init_params={"a": a0, "b": b0, "c": 1},
            table=quad,
            **kw,
        )
        assert res["converged"], res
        assert [res["params"][p] for p in "abc"] == pytest.approx([4, 1.5, 0.75], abs=1e-3)


@pytest.mark.parametrize("bounds", [[0, 1e14], [0, 1e15], [0, 1e18], [0, 1e30], [-1e16, 1e16], [-1e30, 1e30]])
@pytest.mark.parametrize("algorithm", ["", "simplex"])
def test_practically_unbounded_box(tg_app, bounds, algorithm):
    x, y = _line()
    t = _table(tg_app, X=x, Y=y)
    free = tg_app.fit_linear(table=t, x_col="X", y_col="Y", plot_curve=False)
    res = _fit_line(tg_app, t, bounds, 1, algorithm=algorithm, max_iter=2000)
    assert res["converged"], res
    assert res["params"]["b"] == pytest.approx(free["slope"], abs=1e-4)
    assert res["params"]["a"] == pytest.approx(free["intercept"], abs=1e-3)


@pytest.mark.parametrize("bounds", [[0, 1e-15], [1e-16, 9e-16]])
def test_box_of_a_small_parameter_is_not_a_fixed_value(tg_app, bounds):
    # A diffusion coefficient in m^2/s: the width 1e-15 was taken for "lower = upper".
    x = [float(i) for i in range(20)]
    t = _table(tg_app, X=x, Y=[1e16 * 3e-16 * v for v in x])
    res = tg_app.fit_nonlinear(
        formula="1e16*D*x",
        param_names=["D"],
        bounds={"D": bounds},
        init_params={"D": 5e-16},
        table=t,
        x_col="X",
        y_col="Y",
        plot_curve=False,
    )
    assert res["converged"], res
    assert res["params"]["D"] == pytest.approx(3e-16, rel=1e-6, abs=0)


def test_one_sided_bound_of_a_large_parameter(tg_app):
    x = [float(i) for i in range(20)]
    t = _table(tg_app, X=x, Y=[3 * v for v in x])
    res = tg_app.fit_nonlinear(
        formula="N*x*1e-20",
        param_names=["N"],
        bounds={"N": [0, None]},
        init_params={"N": 1e20},
        table=t,
        x_col="X",
        y_col="Y",
        plot_curve=False,
    )
    assert res["converged"], res
    assert res["params"]["N"] == pytest.approx(3e20, rel=1e-6)


def _decays(app):
    rng = random.Random(11)
    x = [0.2 * i for i in range(41)]
    ys = {
        c: [y0 + a * math.exp(-v / 2.5) + 0.02 * rng.gauss(0, 1) for v in x]
        for c, y0, a in (("A", 1, 5), ("B", 2, 3), ("C", 0.5, 4))
    }
    t = _table(app, X=x, **ys)
    return app.plot_xy(t, "X", ["A", "B", "C"]).name


def _rows(res):
    return [list(r.values()) for r in res["summary"]["data"]]


def test_fit_curves_are_not_data_sets_by_default(tg_app):
    g = _decays(tg_app)
    kw = dict(graph=g, model="ExpDec1")
    first = tg_app.fit_global(shared_params=["t"], **kw)
    datasets = tg_app.compare_datasets(curves=[0, 1, 2], **kw)
    tg_app.fit_nonlinear("ExpDec1", graph=g, curve=0)
    again = tg_app.fit_global(shared_params=["t"], **kw)
    assert len(_rows(first)) == 9
    assert _rows(again) == _rows(first)
    default = tg_app.compare_datasets(**kw)
    assert default["df_separate"] == datasets["df_separate"]
    assert default["f_statistic"] == pytest.approx(datasets["f_statistic"], rel=1e-9)
    # a curve named explicitly is still accepted
    named = tg_app.fit_global(shared_params=["t"], curves=[0, 1, 2, 3], **kw)
    assert len(_rows(named)) == 12


def test_batch_peaks_and_average_can_be_repeated(tg_app):
    x = [0.05 * i for i in range(201)]
    t = _table(
        tg_app,
        X=x,
        A=[5 * math.exp(-((v - 3) ** 2)) for v in x],
        B=[4 * math.exp(-((v - 6) ** 2)) for v in x],
    )
    g = tg_app.plot_xy(t, "X", ["A", "B"]).name
    first = tg_app.batch_peaks(graph=g)["summary"]["data"]
    assert len(tg_app.batch_peaks(graph=g)["summary"]["data"]) == len(first)

    t = _table(tg_app, X=x, A=x, B=[v + 2 for v in x])
    g = tg_app.plot_xy(t, "X", ["A", "B"]).name
    for _ in range(3):
        avg = tg_app.table(tg_app.average_curves(graph=g)["table"])
        assert avg.get_column("SD")[:3] == pytest.approx([math.sqrt(2)] * 3)


@pytest.mark.parametrize("shared", [{"shared_params": ["t", "tau"]}, {"shared": {"tau": True}}])
def test_global_fit_refuses_unknown_shared_names(tg_app, shared):
    with pytest.raises(tg.ToriGraphError, match=r"unknown parameter name\(s\).*tau"):
        tg_app.fit_global(graph=_decays(tg_app), model="ExpDec1", **shared)


def test_implicit_fit_refuses_unknown_initial_names(tg_app):
    t = _table(tg_app, X=[1, 0, -1, 0, 0.6], Y=[0, 1, 0, -1, 0.8])
    with pytest.raises(tg.ToriGraphError, match="'initial_values'"):
        tg_app.fit_implicit_odr("circle", table=t, x_col="X", y_col="Y", initial_values={"r": 1})


def test_index_of_a_curve_that_shares_its_y_column(tg_app):
    x = [float(i) for i in range(11)]
    t = _table(tg_app, x=x, y=x, x2=[2 * v for v in x])
    g = tg_app.plot_xy(t, "x", ["y"])
    g.add_curve(t, "y", x_col="x2")
    kw = dict(graph=g.name)
    assert tg_app.fit_linear(curve=0, **kw)["slope"] == pytest.approx(1)
    for call in (
        lambda: tg_app.fit_linear(curve=1, **kw),
        lambda: tg_app.integrate_curve(curve=1, **kw),
        lambda: tg_app.lookup_xy(curve=1, x=8, **kw),
        lambda: tg_app.intersections(g.name, 0, 1),
        lambda: tg_app.intersections(g.name),
        lambda: tg_app.average_curves(**kw),
        lambda: tg_app.fit_global(model="Linear", **kw),
    ):
        with pytest.raises(tg.ToriGraphError, match="same column"):
            call()


def test_same_data_plotted_twice_is_not_ambiguous(tg_app):
    x = [float(i) for i in range(11)]
    t = _table(tg_app, x=x, y=x)
    g = tg_app.plot_xy(t, "x", ["y"])
    g.add_curve(t, "y", x_col="x")
    assert tg_app.fit_linear(graph=g.name, curve=1)["slope"] == pytest.approx(1)


def test_binary_curve_methods_pick_two_different_curves(tg_app):
    x = [float(i) for i in range(6)]
    t = _table(tg_app, x=x, a=x, b=[5 - v for v in x])
    g = tg_app.plot_xy(t, "x", ["a", "b"]).name
    for args in ((), (0,), (1,), (None, 1), (None, 0)):
        pts = tg_app.intersections(g, *args)["points"]
        assert [(p["x"], p["y"]) for p in pts] == [pytest.approx((2.5, 2.5))], args
    with pytest.raises(tg.ToriGraphError, match="two different curves"):
        tg_app.intersections(g, 0, 0)
    out = tg_app.call("curvemath.eval", graph=g, curve_a=0, op="add")
    info = tg_app.lookup_xy(graph=g, curve=out["output_curve"], x=1)
    assert info["y"] == pytest.approx(5)

    single = tg_app.plot_xy(t, "x", ["a"]).name
    with pytest.raises(tg.ToriGraphError, match="two curves"):
        tg_app.intersections(single)


def _tensile(unload_at=()):
    """Strain in % and stress in MPa: E = 70 GPa, Ramberg-Osgood, unloads to 10 % of the load."""
    e, s = [], []
    pending = sorted(unload_at)
    for i in range(1, 451):
        sig = 1.0 * i
        strain = 100 * (sig / 70e3 + 0.002 * (sig / 300.0) ** 10)
        e.append(strain)
        s.append(sig)
        if pending and strain >= pending[0]:
            pending.pop(0)
            down = [sig * (1 - 0.9 * k / 39) for k in range(40)]
            for v in down + down[::-1]:
                e.append(strain - 100 * (sig - v) / 70e3)
                s.append(v)
    return e, s


@pytest.mark.parametrize("loops", [(0.3,), (0.4,), (0.5,), (0.6,), (0.8,), (1,), (2,), (1, 2, 3, 5)])
def test_tensile_unloading_loops_do_not_change_the_result(tg_app, loops):
    def analyse(unload_at):
        e, s = _tensile(unload_at)
        t = tg_app.create_table(data={"e": e, "s": s}, units={"e": "%", "s": "MPa"}).name
        g = tg_app.plot_xy(t, "e", ["s"]).name
        return tg_app.analyze_tensile(graph=g), tg_app.analyze_work_hardening(graph=g)

    ref, ref_wh = analyse(())
    res, wh = analyse(loops)
    assert ref["warnings"] == []
    assert ref["youngs_modulus_gpa"] == pytest.approx(70, rel=0.02)
    for key in ("youngs_modulus_gpa", "proof_stress", "uts", "fracture_strain"):
        assert res[key] == pytest.approx(ref[key], rel=0.02), key
    for key in ("hollomon_n", "hollomon_k", "voce_sigma_s"):
        assert wh[key] == pytest.approx(ref_wh[key], rel=0.01), key
    if loops[0] >= 0.4:  # the loop at 0.3 % follows the elastic line and stays in
        assert len(res["warnings"]) == 1


def test_tensile_strain_noise_and_reversed_rows_are_still_sorted(tg_app):
    rng = random.Random(2)
    e, s = _tensile()
    ref = None
    for strain, stress in (
        (e, s),
        (e[::-1], s[::-1]),
        ([v + 0.002 * rng.gauss(0, 1) for v in e], s),
    ):
        t = tg_app.create_table(data={"e": strain, "s": stress}, units={"e": "%", "s": "MPa"}).name
        res = tg_app.analyze_tensile(graph=tg_app.plot_xy(t, "e", ["s"]).name)
        ref = ref or res
        assert res["warnings"] == []
        assert res["proof_stress"] == pytest.approx(ref["proof_stress"], rel=0.01)


@pytest.mark.parametrize(
    "unit, per_mpa",
    [
        ("MPa", 1),
        ("GPa", 1e-3),
        ("Pa", 1e6),
        ("ksi", 1 / 6.894757),
        ("psi", 1000 / 6.894757),
        ("kN/mm^2", 1e-3),
        ("kgf/mm^2", 1 / 9.80665),
        ("N/mm^2", 1),
    ],
)
def test_youngs_modulus_in_gpa_for_every_stress_unit(tg_app, unit, per_mpa):
    e, s = _tensile()
    t = tg_app.create_table(data={"e": e, "s": [v * per_mpa for v in s]}, units={"e": "%", "s": unit}).name
    res = tg_app.analyze_tensile(graph=tg_app.plot_xy(t, "e", ["s"]).name)
    assert res["youngs_modulus_gpa"] == pytest.approx(70, rel=0.02)
    assert res["warnings"] == []


def test_unknown_stress_unit_is_reported(tg_app):
    e, s = _tensile()
    t = tg_app.create_table(data={"e": e, "s": s}, units={"e": "%", "s": "bar"}).name
    res = tg_app.analyze_tensile(graph=tg_app.plot_xy(t, "e", ["s"]).name)
    assert any("bar" in w for w in res["warnings"])


@pytest.mark.parametrize("descending", [False, True])
def test_fft_of_a_curve_with_blank_rows_and_explicit_interval(tg_app, descending):
    x = [0.01 * i for i in range(60)]
    y = [None if i in (5, 17, 40) else math.sin(2 * math.pi * 10 * v) + 0.3 for i, v in enumerate(x)]
    if descending:
        x, y = x[::-1], y[::-1]
    t = tg_app.create_table(data={"X": x, "Y": y}).name
    g = tg_app.plot_xy(t, "X", ["Y"]).name

    def freqs(res):
        tab = tg_app.table(res["table"])
        return tab.get_column(0)

    by_table = freqs(tg_app.fft(table=t, real_col="Y", sampling=0.01, normalize=False, shift=False))
    by_curve = freqs(tg_app.fft(graph=g, curve=0, sampling=0.01, normalize=False, shift=False))
    # the blank rows are interpolated: the step of the data is kept
    assert len(by_table) == 60 and by_table[1] == pytest.approx(1 / 0.6)
    assert by_curve == pytest.approx(by_table, rel=1e-9)


# --- the same data in other units -------------------------------------------------------------
# Every method below is run on data of order 1 and on the same data times powers of 2 (exact in
# binary). The result must be the first one times the powers given with each quantity.
# (x factor, y factor): 2**-50 is about 1e-15 (fs, fA), 2**40 about 1e12
SCALES = [
    (2.0**-50, 1),
    (2.0**-20, 1),
    (2.0**40, 1),
    (1, 2.0**-50),
    (1, 2.0**40),
    (2.0**-30, 2.0**-30),
    (2.0**30, 2.0**-40),
]


def _peak(v, height, center, fwhm):
    return height * math.exp(-4 * math.log(2) * ((v - center) / fwhm) ** 2)


def _unit_data(shape):
    rng = random.Random(5)
    noise = [0.05 * rng.gauss(0, 1) for _ in range(258)]
    start = 0.125 if shape in ("mm", "hill") else 0.0 if shape in ("dec", "dec2", "grow", "sat", "rat", "rich") else 2.0
    x = [start + 0.125 * i for i in range(129)]
    f = {
        "peak": lambda v: _peak(v, 10, 8, 2.6) + 2,
        "peaks": lambda v: _peak(v, 10, 6, 1.2) + _peak(v, 6, 11, 1.6) + 2,
        "lognormal": lambda v: 1 + 80 / v * math.exp(-(math.log(v / 7) ** 2) / 0.18),
        "line": lambda v: 3 + 0.7 * v,
        "cubic": lambda v: 2 + 3 * v - 0.5 * v**2 + 0.02 * v**3,
        "knot": lambda v: 3 + 0.7 * v + 2 * max(0.0, v - 8),
        "step": lambda v: 1 + 9 / (1 + math.exp(-(v - 9) / 1.1)),
        "sine": lambda v: 1 + 4 * math.sin(2 * math.pi * v / 3.1),
        "dec": lambda v: 1 + 20 * math.exp(-v / 3),
        "dec2": lambda v: 1 + 20 * math.exp(-v / 1.2) + 10 * math.exp(-v / 6),
        "grow": lambda v: 1 + 0.2 * math.exp(v / 4),
        "sat": lambda v: 15 * (1 - math.exp(-v / 4)),
        "mm": lambda v: 20 * v / (4 + v),
        "hill": lambda v: 1 + 20 * v**2.5 / (5**2.5 + v**2.5),
        "rich": lambda v: 20 * (1 + 0.5 * math.exp(-0.6 * (v - 7))) ** -2,
        "rat": lambda v: (2 + 3 * v) / (1 + 0.2 * v),
        "rat1": lambda v: (2 + 3 * v) / (1 + 0.1 * v + 0.05 * v * v),
    }
    if shape == "circle":
        t = [2 * math.pi * i / 40 for i in range(40)]
        return (
            [5 + 3 * math.cos(v) + e / 5 for v, e in zip(t, noise)],
            [4 + 3 * math.sin(v) + e / 5 for v, e in zip(t, noise[50:])],
        )
    return x, [f[shape](v) + e for v, e in zip(x, noise)]


X, Y, XY, ONE = (1, 0), (0, 1), (1, 1), (0, 0)


def _params(res):
    out = dict(res["params"])
    out.update({f"{k} se": v for k, v in res["errors"].items()})
    out["r2"] = res["r2"]
    assert res["converged"], res
    return out


def _model(name, shape, powers, **kw):
    def run(app, graph, sx, sy):
        return _params(app.fit_nonlinear(name, graph=graph, curve=0, plot_curve=False, **kw))

    both = {**powers, "r2": ONE}
    if "weighting" not in kw:  # the weights 1/y give errors that go with sqrt(y)
        both.update({f"{k} se": p for k, p in powers.items()})
    return pytest.param(shape, run, both, id="-".join([name, *map(str, kw.values())]))


def _formula(app, graph, sx, sy):
    # a polynomial written by the user: the coefficients start at 0 and have units of their own
    return _params(
        app.fit_nonlinear(
            formula="a+b*x+c*x^2+d*x^3",
            param_names=["a", "b", "c", "d"],
            init_params={"a": 0, "b": 0, "c": 0, "d": 0},
            graph=graph,
            curve=0,
            plot_curve=False,
        )
    )


def _global_line(app, graph, sx, sy):
    res = app.fit_global(graph=graph, curves=[0, 1], model="Linear", shared_params=["B"])
    assert res["converged"], res
    values, errors = (app.table(res["summary_table"]).get_column(i) for i in (3, 4))
    return {"a0": values[0], "b": values[1], "a1": values[2], "b se": errors[1]}


def _peaks(profile, **kw):
    def run(app, graph, sx, sy):
        res = app.analyze_peaks(
            graph=graph, curve=0, profile=profile, baseline="constant", integrate=True, create_residuals=True, **kw
        )
        assert res["converged"], res
        out = {"r2": res["r2"], "count": res["peak_count"]}
        for i, row in enumerate(res["integration"]["data"]):
            out.update({f"{key} {i}": row[key] for key in _PEAK_POWERS if key in row})
        band = app.table(res["residuals_table"]).get_data_dict()
        out["residual"] = band["Residual"][40]
        return out

    return run


_PEAK_POWERS = {"Center": X, "Centroid": X, "FWHM": X, "Height": Y, "IntegratedArea": XY, "AreaPercent": ONE}
_TWO_PEAKS = {f"{k} {i}": p for k, p in _PEAK_POWERS.items() for i in (0, 1)}


def _piecewise_knot(app, graph, sx, sy):
    res = app.fit_piecewise(2, graph=graph, curve=0, annotate=False)
    return {
        "knot": res["breakpoints_x"][0],
        "knot se": res["breakpoints_x_se"][0],
        "s0": res["slopes"][0],
        "s1": res["slopes"][1],
    }


def _circle(app, graph, sx, sy):
    if sx != sy:  # a circle in one unit only
        return None
    return _params(app.fit_implicit_odr(graph=graph, curve=0, model="circle"))


def _fsd(app, graph, sx, sy):
    res = app.fsd(graph=graph, curve=0, gamma=0.5 * sx, k=1.5)
    y = app.table(res["output_curve"].rsplit("_", 1)[0]).get_data_dict()["FSDSharpened"]
    return {f"y{i}": y[i] for i in (10, 32, 40, 72, 100)}


def _impedance(model):
    def run(app, graph, sx, sy):
        freq = [10 ** (4.6 - 0.1 * i) for i in range(60)]
        n = 0.9 if model == "Randles_CPE" else 1.0
        z = [10 + 100 / (1 + 100 * 1e-5 * (2j * math.pi * f) ** n) for f in freq]
        t = app.create_table(data={"f": freq, "re": [v.real * sy for v in z], "im": [v.imag * sy for v in z]})
        res = app.eis_fit(t, model=model)
        return {k: res[k] for k in ("rs", "rct", "n_cpe", "f_peak_hz")}

    return run


def _gadget(mode, *keys):
    def run(app, graph, sx, sy):
        app.attach_gadget(
            graph, mode, curve=0, x_min=4 * sx, x_max=14 * sx, y_min=-20 * sy, y_max=60 * sy
        )
        res = app.query_gadget(graph)
        return dict(zip(keys, (res["primary_metric"], res["secondary_metric"])))

    return run


UNIT_CASES = [
    _model("Gauss", "peak", {"y0": Y, "A": XY, "xc": X, "w": X}),
    _model("GaussAmp", "peak", {"y0": Y, "A": Y, "xc": X, "w": X}),
    _model("PseudoVoigt1", "peak", {"y0": Y, "A": XY, "xc": X, "w": X}),
    _model("LogNormal", "lognormal", {"y0": Y, "A": XY, "xc": X, "w": ONE}),
    _model("ExpDec1", "dec", {"y0": Y, "A": Y, "t": X}),
    _model("ExpDec1", "dec", {"y0": Y, "A": Y, "t": X}, algorithm="simplex", max_iter=2000),
    _model("ExpDec1", "dec", {"y0": Y, "A": Y, "t": X}, weighting="statistical"),
    _model("ExpDec2", "dec2", {"y0": Y, "A1": Y, "t1": X, "A2": Y, "t2": X}),
    _model("ExpGrow1", "grow", {"y0": Y, "A": Y, "t": X}),
    _model("BoxLucas1", "sat", {"a": Y, "b": (-1, 0)}),
    _model("Boltzmann", "step", {"A1": Y, "A2": Y, "x0": X, "dx": X}),
    _model("DoseResp", "step", {"A1": Y, "A2": Y, "logx0": X, "p": (-1, 0)}),
    _model("Logistic", "hill", {"A1": Y, "A2": Y, "x0": X, "p": ONE}),
    _model("Richards", "rich", {"a": Y, "xc": X, "d": ONE, "k": (-1, 0)}),
    _model("MichaelisMenten", "mm", {"Vmax": Y, "Km": X}),
    _model("Sine", "sine", {"y0": Y, "A": Y, "w": X}),
    _model("Cubic", "cubic", {"a0": Y, "a1": (-1, 1), "a2": (-2, 1), "a3": (-3, 1)}),
    _model("Rational0", "rat", {"a": (-1, 0), "b": Y, "c": (-1, 1)}),
    _model("Rational1", "rat1", {"a0": Y, "a1": (-1, 1), "b1": (-1, 0), "b2": (-2, 0)}),
    pytest.param("cubic", _formula, {"a": Y, "b": (-1, 1), "c": (-2, 1), "d": (-3, 1)}, id="formula"),
    pytest.param("line", _global_line, {"a0": Y, "b": (-1, 1), "a1": Y, "b se": (-1, 1)}, id="global"),
    pytest.param("peaks", _peaks("Gauss", peak_count=2), {**_TWO_PEAKS, "residual": Y, "r2": ONE}, id="peaks-Gauss"),
    pytest.param(
        "peaks", _peaks("Lorentz", peak_count=2), {**_TWO_PEAKS, "residual": Y, "r2": ONE}, id="peaks-Lorentz"
    ),
    pytest.param("peaks", _peaks("Gauss"), {**_TWO_PEAKS, "count": ONE}, id="peaks-found"),
    pytest.param("knot", _piecewise_knot, {"knot": X, "knot se": X, "s0": (-1, 1), "s1": (-1, 1)}, id="piecewise"),
    pytest.param("circle", _circle, {"xc": X, "yc": Y, "R": X, "R se": X}, id="circle"),
    pytest.param("peaks", _fsd, {f"y{i}": Y for i in (10, 32, 40, 72, 100)}, id="fsd"),
    pytest.param("line", _impedance("Randles"), {"rs": Y, "rct": Y, "f_peak_hz": ONE}, id="Randles"),
    pytest.param(
        "line", _impedance("Randles_CPE"), {"rs": Y, "rct": Y, "n_cpe": ONE, "f_peak_hz": ONE}, id="Randles-CPE"
    ),
    pytest.param("step", _gadget("quick_sigmoidal", "ec50", "r2"), {"ec50": X, "r2": ONE}, id="gadget-sigmoid"),
    pytest.param("step", _gadget("rise_time", "rise"), {"rise": X}, id="gadget-rise-time"),
    pytest.param("peaks", _gadget("intersect", "count", "x"), {"count": ONE, "x": X}, id="gadget-intersect"),
]


@pytest.mark.parametrize("shape, run, powers", UNIT_CASES)
def test_results_do_not_depend_on_the_units(tg_app, shape, run, powers):
    x, y = _unit_data(shape)
    want = None
    wrong = []
    for sx, sy in [(1, 1), *SCALES]:
        tg_app.new_project(force=True)
        t = _table(tg_app, x=[v * sx for v in x], y=[v * sy for v in y], z=[(0.5 * v + 1.7) * sy for v in y])
        try:
            got = run(tg_app, tg_app.plot_xy(t, "x", ["y", "z"]).name, sx, sy)
        except tg.ToriGraphError as exc:
            wrong.append((sx, sy, str(exc)))
            continue
        if got is None:
            continue
        if want is None:
            want = got
            continue
        for key, (px, py) in powers.items():
            expected = want[key] * float(sx) ** px * float(sy) ** py
            if got[key] != pytest.approx(expected, rel=2e-3, abs=0):
                wrong.append((sx, sy, key, got[key], expected))
    assert not wrong


@pytest.mark.parametrize("sy", [1, 1e6, 1e8, 1e-12])
def test_piecewise_breakpoint_error_is_the_delta_method_value(tg_app, sy):
    # reference: Muggeo's delta method, i.e. the regression on 1, x, (x-t)+, -(x>t)
    rng = random.Random(7)
    x = [0.25 * i for i in range(81)]
    y = [v + 2 * max(0.0, v - 9) + 0.3 * rng.gauss(0, 1) for v in x]
    t = _table(tg_app, X=x, Y=[v * sy for v in y])
    res = tg_app.fit_piecewise(segments=2, table=t, x_col="X", y_col="Y", annotate=False)
    knot, (s0, s1) = res["breakpoints_x"][0], res["slopes"]
    a = res["intercept0"] / sy
    s0, s1 = s0 / sy, s1 / sy
    rows = [[1.0, v, max(0.0, v - knot), -(s1 - s0) * (v > knot)] for v in x]
    rss = sum((w - (a + s0 * v + (s1 - s0) * max(0.0, v - knot))) ** 2 for v, w in zip(x, y))
    # solve (J^T J) c = e4 by Gauss-Jordan: c[3] is the variance factor of the knot
    m = [[sum(r[i] * r[j] for r in rows) for j in range(4)] + [float(i == 3)] for i in range(4)]
    for i in range(4):
        m[i] = [v / m[i][i] for v in m[i]]
        for j in range(4):
            if j != i:
                m[j] = [v - m[j][i] * w for v, w in zip(m[j], m[i])]
    assert res["breakpoints_x_se"][0] == pytest.approx(math.sqrt(rss / (len(x) - 4) * m[3][4]), rel=0.02)


def test_constant_data_is_reported_as_no_peak_fit(tg_app):
    t = _table(tg_app, X=range(20), Y=[3.0] * 20)
    res = tg_app.analyze_peaks(graph=tg_app.plot_xy(t, "X", ["Y"]).name, curve=0)
    assert res["converged"] is False
    assert "constant" in res["convergence_message"]


def test_fsd_refuses_parameters_it_would_change(tg_app):
    x, y = _unit_data("peaks")
    g = tg_app.plot_xy(_table(tg_app, x=x, y=y), "x", ["y"]).name
    res = tg_app.fsd(graph=g, curve=0, gamma=0.4, k=1.5)
    assert (res["gamma"], res["k"]) == (0.4, 1.5)
    for bad in ({"gamma": 0.4, "k": 8}, {"gamma": 0.4, "k": 0.5}, {"gamma": -1}, {"gamma": 0}):
        with pytest.raises(tg.ToriGraphError):
            tg_app.fsd(graph=g, curve=0, **bad)


def test_polynomial_fit_adds_a_text_box_only_when_asked(torigraph_exe, tmp_path, monkeypatch):
    # with the default preferences ("paste results to plot" is on), not those of this machine
    monkeypatch.setenv("TORIGRAPH_SETTINGS_INI", str(tmp_path / "settings.ini"))
    x = [1 + 0.5 * i for i in range(12)]
    with tg.launch(exe_path=torigraph_exe, headless=True) as app:
        t = _table(app, x=x, y=[3 + 2 * v + math.sin(9 * v) for v in x])

        def boxes(**kw):
            g = app.plot_xy(t, "x", ["y"]).name
            app.fit_polynomial(2, graph=g, **kw)
            return len(app.call("graph.inspect", graph=g)["layers"][0]["text_markers"])

        assert boxes() == 0
        assert boxes(show_legend=False) == 0
        assert boxes(show_legend=True) == 1


def test_residuals_and_gadget_tables_are_written_in_one_go(tg_app):
    # 4000 rows took 18 s when the tables were filled cell by cell
    n = 4000
    rng = random.Random(1)
    x = [-20 + 40 * i / (n - 1) for i in range(n)]
    y = [10 * math.exp(-v * v / 2) + rng.gauss(0, 0.05) for v in x]
    g = tg_app.plot_xy(_table(tg_app, x=x, y=y), "x", ["y"]).name
    start = time.perf_counter()
    res = tg_app.analyze_peaks(
        graph=g, curve=0, profile="Gauss", peak_count=1, baseline="none", create_residuals=True
    )
    took = time.perf_counter() - start
    d = tg_app.table(res["residuals_table"]).get_data_dict()
    assert len(d["Residual"]) == n
    for i in (0, 2000, n - 1):
        assert d["Residual"][i] == pytest.approx(y[i] - d["Y_Fit"][i], abs=1e-9)
    assert took < 6

    tg_app.attach_gadget(g, "differentiate", x_min=-20, x_max=20)
    start = time.perf_counter()
    res = tg_app.query_gadget(g, create_table=True)
    took = time.perf_counter() - start
    d = tg_app.table(res["table"]).get_data_dict()
    assert len(next(iter(d.values()))) == n
    assert took < 6


def _rotated_ellipse(sx=1.0, sy=1.0, noise=0.02, n=40, theta=0.6):
    rng = random.Random(1)
    x, y = [], []
    for i in range(n):
        v = 2 * math.pi * i / n
        u, w = 4 * math.cos(v), 1.5 * math.sin(v)
        x.append((3 + u * math.cos(theta) - w * math.sin(theta) + noise * rng.gauss(0, 1)) * sx)
        y.append((5 + u * math.sin(theta) + w * math.cos(theta) + noise * rng.gauss(0, 1)) * sy)
    return x, y


ELLIPSE_SCALES = [(1, 1), (1e3, 1), (1, 1e6), (1e6, 1), (1e-6, 1), (1, 1e-6), (1e-6, 1e6), (1e6, 1e6)]


@pytest.mark.parametrize("sx,sy", ELLIPSE_SCALES)
def test_implicit_ellipse_with_axes_of_very_different_size(tg_app, sx, sy):
    x, y = _rotated_ellipse(sx, sy)
    res = tg_app.fit_implicit_odr(
        table=_table(tg_app, X=x, Y=y), x_col="X", y_col="Y", model="ellipse", plot_curve=False
    )
    p, e = res["params"], res["errors"]
    assert res["converged"], res
    c, s = math.cos(p["theta"]), math.sin(p["theta"])
    # centre and the half width / half height of the ellipse, in units of the data
    got = (p["xc"] / sx, p["yc"] / sy, math.hypot(p["a"] * c, p["b"] * s) / sx, math.hypot(p["a"] * s, p["b"] * c) / sy)
    want = (3, 5, math.hypot(4 * math.cos(0.6), 1.5 * math.sin(0.6)), math.hypot(4 * math.sin(0.6), 1.5 * math.cos(0.6)))
    assert got == pytest.approx(want, abs=0.05), res
    assert all(v is not None and v > 0 for v in e.values()), res


def test_superellipse_with_a_degenerate_exponent_is_not_converged(tg_app):
    # points on a turned ellipse: the best upright superellipse has corners (n without limit)
    x, y = _rotated_ellipse()
    res = tg_app.fit_implicit_odr(
        table=_table(tg_app, X=x, Y=y), x_col="X", y_col="Y", model="superellipse", plot_curve=False
    )
    assert abs(res["params"]["n"]) < 20 or not res["converged"], res
    assert res["converged"] or res["convergence_message"]


@pytest.mark.parametrize("sx,sy", ELLIPSE_SCALES + [(1e-6, 1e-6)])
def test_implicit_custom_formula_is_right_or_not_converged(tg_app, sx, sy):
    x, y = _rotated_ellipse(sx, sy, theta=0.0)
    t = _table(tg_app, X=x, Y=y)
    for names in (["p", "q", "a", "b"], ["x0", "y0", "rx", "ry"]):
        res = tg_app.fit_implicit_odr(
            table=t,
            x_col="X",
            y_col="Y",
            formula="(x-{})^2/{}^2+(y-{})^2/{}^2-1".format(names[0], names[2], names[1], names[3]),
            param_names=names,
            plot_curve=False,
        )
        got = [abs(res["params"][n] or 0) / u for n, u in zip(names, (sx, sy, sx, sy))]
        right = got == pytest.approx([3, 5, 4, 1.5], abs=0.05)
        assert right or not res["converged"], res
        assert res["converged"] or res["convergence_message"]
        if names[0] == "x0" or sx == sy == 1:
            assert right and res["converged"], res


@pytest.mark.parametrize("formula,name", [("y-2*x-1+0*m", "m"), ("y-ln(-m*x-1)", "m")])
def test_implicit_formula_without_a_solution_is_not_converged(tg_app, formula, name):
    t = _table(tg_app, X=[0, 1, 2, 3, 4, 5], Y=[1, 3.1, 5, 7, 9.1, 11])
    res = tg_app.fit_implicit_odr(table=t, x_col="X", y_col="Y", formula=formula, param_names=[name], plot_curve=False)
    assert not res["converged"] and res["convergence_message"], res
    assert res["errors"][name] is None


FIT_X = [0.5 * i for i in range(21)]


@pytest.mark.parametrize("model,free", [("Gauss", "xc"), ("Lorentz", "w"), ("Boltzmann", "x0")])
@pytest.mark.parametrize("algorithm", ["", "simplex"])
def test_parameters_without_influence_are_not_reported_as_exact(tg_app, model, free, algorithm):
    t = _table(tg_app, X=FIT_X, Y=[5.0] * 21)
    res = tg_app.fit_nonlinear(model, table=t, x_col="X", y_col="Y", plot_curve=False, algorithm=algorithm)
    assert not res["converged"], res
    assert res["errors"][free] is None, res
    # the simplex may also run out of iterations on the flat valley
    assert free in res["convergence_message"] or (algorithm and res["convergence_message"]), res


def test_redundant_parameters_are_not_converged(tg_app):
    rng = random.Random(3)
    t = _table(tg_app, X=FIT_X, Y=[1 + 2 * v + 0.05 * rng.gauss(0, 1) for v in FIT_X])
    kw = dict(table=t, x_col="X", y_col="Y", plot_curve=False)
    res = tg_app.fit_nonlinear(formula="a*b*x+c", param_names=["a", "b", "c"], **kw)
    assert not res["converged"], res
    assert res["errors"]["a"] is None and res["errors"]["b"] is None
    assert 0 < res["errors"]["c"] < 0.1  # determined, and its error as well
    # one of the two fixed: an ordinary straight line
    res = tg_app.fit_nonlinear(formula="a*b*x+c", param_names=["a", "b", "c"], fixed=["a"], **kw)
    assert res["converged"], res
    assert res["errors"]["b"] > 0


@pytest.mark.parametrize("offset", [0, 5e6, 1e9])
def test_peak_far_from_x_zero(tg_app, offset):
    def gauss(u):
        return 1 + 20 * math.exp(-2 * ((u - 3.3) / 10) ** 2)

    rng = random.Random(4)
    u = [i - 50 for i in range(101)]
    x = [offset + v for v in u]
    y = [gauss(v) + 0.2 * rng.gauss(0, 1) for v in u]
    t = _table(tg_app, X=x, Y=y, Y2=[2 * v for v in y])
    kw = dict(table=t, x_col="X", y_col="Y", plot_curve=False)
    formula, names = "y0+A*exp(-2*((x-xc)/w)^2)", ["y0", "A", "xc", "w"]
    init = {"y0": 0.8, "A": 18, "xc": offset + 3, "w": 9}
    results = [
        tg_app.fit_nonlinear("GaussAmp", **kw),
        tg_app.fit_implicit_odr(formula="y-(" + formula + ")", param_names=names, initial_values=init, **kw),
    ]
    for res in results:
        assert res["converged"], res
        assert res["params"]["xc"] - offset == pytest.approx(3.3, abs=0.2), res
        assert 0.005 < res["errors"]["xc"] < 0.2, res


@pytest.mark.parametrize("method", ["huber", "bisquare", "quantile"])
def test_robust_line_far_from_x_zero_converges(tg_app, method):
    rng = random.Random(3)
    y = [1 + 2 * v + 0.05 * rng.gauss(0, 1) for v in FIT_X]
    res = []
    for offset in (0, 1e9):
        kw = dict(table=_table(tg_app, X=[offset + v for v in FIT_X], Y=y), x_col="X", y_col="Y")
        res.append(tg_app.fit_quantile(tau=0.5, **kw) if method == "quantile" else tg_app.fit_robust(method=method, **kw))
        assert res[-1]["converged"], res[-1]
    assert res[1]["slope"] == pytest.approx(res[0]["slope"], rel=1e-4)


def test_polynomial_needs_enough_different_x_values(tg_app):
    t = _table(tg_app, X=[1, 1, 1, 2, 2, 2, 2], Y=[1, 1.1, 0.9, 2, 2.1, 1.9, 2])
    for order in (2, 3):
        with pytest.raises(tg.ToriGraphError, match="distinct X"):
            tg_app.fit_polynomial(order=order, table=t, x_col="X", y_col="Y")
    t = _table(tg_app, X=[1, 1, 2, 2, 3, 3], Y=[1, 1.1, 2, 2.1, 2.9, 3])
    assert tg_app.fit_polynomial(order=2, table=t, x_col="X", y_col="Y")["ok"]


def test_collinear_predictors_have_no_standard_errors(tg_app):
    rng = random.Random(3)
    t = _table(
        tg_app,
        A=FIT_X,
        B=[2 * v for v in FIT_X],
        C=[rng.random() for _ in FIT_X],
        K=[1.0] * 21,
        Y=[1 + v + 0.1 * rng.gauss(0, 1) for v in FIT_X],
    )
    res = tg_app.fit_mlr(table=t, x_cols=["A", "B"], y_col="Y")
    assert res["std_errors"][0] > 0
    assert res["std_errors"][1:] == [None, None] and res["p_values"][1:] == [None, None], res
    res = tg_app.fit_mlr(table=t, x_cols=["A", "K"], y_col="Y")
    assert res["std_errors"][1] > 0
    assert res["std_errors"][0] is None and res["std_errors"][2] is None, res
    res = tg_app.fit_mlr(table=t, x_cols=["A", "C"], y_col="Y")
    assert all(v > 0 for v in res["std_errors"]), res


def test_logistic_fit_of_separated_groups_is_not_converged(tg_app):
    t = _table(tg_app, A=FIT_X, Y=[0] * 10 + [1] * 11)
    assert not tg_app.fit_logistic(t, "A", "Y")["converged"]


def test_surface_fit_on_a_line_of_points_is_not_converged(tg_app):
    rng = random.Random(3)
    a = [0.5 * i for i in range(30)]
    t = _table(tg_app, X=a, Y=a, Z=[v + 0.1 * rng.gauss(0, 1) for v in a])
    kw = dict(table=t, x_col="X", y_col="Y", z_col="Z")
    for model in ({"model": "plane"}, {"model": "custom", "formula": "z0+a*x+b*y"}):
        res = tg_app.fit_surface_3d(**model, **kw)
        assert not res["converged"], res
        assert res["errors"]["a"] is None and res["errors"]["b"] is None, res


def test_global_fit_with_an_undetermined_parameter_is_not_converged(tg_app):
    t = _table(tg_app, X=FIT_X, A=[5.0] * 21, B=[6.0] * 21)
    g = tg_app.plot_xy(t, "X", ["A", "B"]).name
    res = tg_app.fit_global(graph=g, model="Gauss", shared_params=["w"])
    assert not res["converged"] and "w" in res["convergence_message"], res


def _arc(n, a, b, theta, noise=0.0, turn=2 * math.pi, seed=1, xc=2.0, yc=1.0, phase=0.0):
    """n points on an ellipse; the last one ends the arc unless the whole outline is covered."""
    rng = random.Random(seed)
    x, y = [], []
    for i in range(n):
        v = phase + turn * i / (n if turn > 6 else n - 1)
        u, w = a * math.cos(v), b * math.sin(v)
        x.append(xc + u * math.cos(theta) - w * math.sin(theta) + noise * rng.gauss(0, 1))
        y.append(yc + u * math.sin(theta) + w * math.cos(theta) + noise * rng.gauss(0, 1))
    return x, y


def _odr(app, xy, **kw):
    t = _table(app, X=xy[0], Y=xy[1])
    return app.fit_implicit_odr(table=t, x_col="X", y_col="Y", plot_curve=False, **kw)


@pytest.mark.parametrize("n,r,xc,yc,phase", [(8, 1, 2, 1, 0), (12, 5, 0, 0, 0.3), (12, 1, 1e5, -3e4, 0.3), (6, 1e-6, 3e-6, 0, 0)])
def test_ellipse_fit_of_an_exact_circle_has_no_angle(tg_app, n, r, xc, yc, phase):
    res = _odr(tg_app, _arc(n, r, r, 0, xc=xc, yc=yc, phase=phase), model="ellipse")
    p, e = res["params"], res["errors"]
    assert (p["a"] / r, p["b"] / r) == pytest.approx((1, 1), abs=1e-6), res
    assert ((p["xc"] - xc) / r, (p["yc"] - yc) / r) == pytest.approx((0, 0), abs=1e-6), res
    assert abs(p["theta"]) < 10, res  # was 1e43
    assert e["theta"] is None and all(e[k] is not None for k in ("xc", "yc", "a", "b")), res
    assert not res["converged"] and "theta" in res["convergence_message"], res


CIRCLE = {"formula": "(x-a)^2+(y-b)^2-r^2", "param_names": ["a", "b", "r"]}


@pytest.mark.parametrize("init", [None, {"a": 2, "b": 1, "r": 1}, {"a": 1, "b": 0.5}, {"r": 1.2}])
def test_four_exact_points_determine_a_circle(tg_app, init):
    kw = {} if init is None else {"initial_values": init}
    models = [CIRCLE] if init else [CIRCLE, {"model": "circle"}]
    for model in models:
        res = _odr(tg_app, ([3, 2, 1, 2], [1, 2, 1, 0]), **model, **kw)
        assert res["converged"] and not res["convergence_message"], res
        assert sorted(res["params"].values()) == pytest.approx([1, 1, 2], abs=1e-9), res
        assert all(v is not None and v < 1e-6 for v in res["errors"].values()), res


def test_exact_line_from_the_exact_start(tg_app):
    x = [0.25 * i for i in range(41)]
    res = _odr(
        tg_app, (x, [1 + 2 * v for v in x]), formula="y-m*x-q", param_names=["m", "q"], initial_values={"m": 2, "q": 1}
    )
    assert res["converged"] and res["errors"] == {"m": 0, "q": 0}, res


@pytest.mark.parametrize("slope", [2e3, 2e-3])
@pytest.mark.parametrize("start", [None, 1, 20, 100])
def test_implicit_line_with_axes_of_different_units(tg_app, slope, start):
    x = [2.5 * i / slope for i in range(41)]
    kw = {} if start is None else {"initial_values": {"m": start * slope / 2e3, "q": start}}
    res = _odr(tg_app, (x, [1 + slope * v for v in x]), formula="y-m*x-q", param_names=["m", "q"], **kw)
    assert res["converged"], res  # "depends on the initial values", or converged at the start slope
    assert (res["params"]["m"] / slope, res["params"]["q"]) == pytest.approx((1, 1), abs=1e-6), res


@pytest.mark.parametrize("start", [(1, 0.5, 1.2), (1, 0.5, 1), (0.5, 0.5, 1.2), (3, 2, 1.2), (2, 0, 1), (10, 10, 1)])
def test_circle_is_found_when_the_centre_has_to_pass_a_point(tg_app, start):
    for seed in range(8):
        xy = _arc(12, 1, 1, 0, noise=0.01, seed=seed, phase=0.1 * seed)
        res = _odr(tg_app, xy, **CIRCLE, initial_values=dict(zip("abr", start)))
        assert res["converged"], (seed, res)
        p = res["params"]
        assert (p["a"], p["b"], abs(p["r"])) == pytest.approx((2, 1, 1), abs=0.03), (seed, res)


@pytest.mark.parametrize("turn", [2.2, 3.1])
def test_ellipse_from_a_short_arc(tg_app, turn):
    for seed in range(1, 7):
        res = _odr(tg_app, _arc(40, 4, 1.5, 0.6, noise=0.02, turn=turn, seed=seed), model="ellipse")
        assert res["converged"] and res["r2"] > 0.9998, (seed, res)  # 0.996 in the wrong minimum
        axes = sorted([res["params"]["a"], res["params"]["b"]])
        errors = res["errors"]
        assert axes[1] == pytest.approx(4, abs=5 * max(errors["a"], errors["b"])), (seed, res)
        assert axes[0] == pytest.approx(1.5, abs=5 * max(errors["a"], errors["b"])), (seed, res)


def test_fits_with_too_few_points_say_so(tg_app):
    x, y = [0.0, 1.0, 2.0, 3.5], [1.0, 2.5, 2.0, 4.0]
    for model in ("ellipse", "superellipse"):
        with pytest.raises(tg.ToriGraphError, match="requires >= 5 points"):
            _odr(tg_app, (x, y), model=model)
    t = _table(tg_app, X=x[:3], Y=[1, 0, 2], Z=y[:3], W=[2 * v for v in y[:3]])
    col = dict(table=t, x_col="X", y_col="Y", z_col="Z")
    assert "4" in tg_app.fit_surface_3d(model="plane", **col)["convergence_message"]
    g = tg_app.plot_xy(t, "X", ["Z", "W"]).name
    res = tg_app.fit_global(graph=g, model="Gauss", shared_params=["w"])
    assert not res["ok"] and "4" in res["convergence_message"], res
    assert tg_app.compare_datasets(graph=g, model="Gauss")["message"]
    assert tg_app.fit_mlr(table=t, x_cols=["X", "Y", "W"], y_col="Z")["message"]
    assert tg_app.fit_logistic(table=t, x_cols=["X", "Z"], y_col="Y")["convergence_message"]
    res = tg_app.compare_models(models=["Gauss", "Linear"], table=t, x_col="X", y_col="Z")["comparison"]["data"]
    assert [r["Model"] for r in res] == ["Linear", "Gauss"], res
    assert res[1]["Rank"] is None and "4" in res[1]["Convergence"], res
    t = _table(tg_app, X=[0, 1, 0, 1], Y=[0, 0, 1, 1], Z=[1, 2, 3, 5])
    res = tg_app.fit_surface_3d(model="gaussian2d", table=t, x_col="X", y_col="Y", z_col="Z")
    assert not res["ok"] and "7" in res["convergence_message"], res


# Other name of a parameter -> the names of which one must be documented
ALIASES = {
    "add_sd_band": "sd_band",
    "after_col": "col_b",
    "alpha": "transparency",
    "alpha_col": "y_col",
    "axis": "orientation",
    "background_alpha bg_alpha": "background_alpha",
    "band_path dos_path path": "eigenval_path doscar_path ole_path image_path",
    "bands_table": "band_table",
    "baseline_mode": "baseline",
    "before_col": "col_a",
    "bg_color": "background_color",
    "bootstrap_samples": "bootstrap",
    "by_col": "by",
    "categories": "labels",
    "category_col": "label_col",
    "celsius": "temp_in_celsius",
    "circuit fit_cpe": "model",
    "clear_all": "all",
    "cmap colormap palette": "palette colormap",
    "col": "cols value_col by",
    "col_a": "y1_col x_col",
    "col_b": "y2_col y_col",
    "col_gap": "col_spacing",
    "col_names": "columns",
    "color_tol": "tolerance",
    "cols": "a_col u_col",
    "colorbar": "legend",
    "columns": "cols",
    "comments": "with_comments",
    "conf_level": "level",
    "control_col control_group": "control",
    "curve_index from_index": "curve curve_a",
    "cutoff_high high_freq": "high_cutoff",
    "cutoff_low low_freq": "cutoff",
    "dataset name": "id",
    "degrees units": "radians",
    "delta": "direction",
    "deriv_order": "order",
    "direction": "mode",
    "down_cols": "down_dos_cols",
    "dt": "sampling",
    "dx_col": "u_col",
    "dy_col": "v_col",
    "e_fermi": "fermi_energy",
    "elastic_x_max": "elastic_max",
    "elastic_x_min": "elastic_min",
    "enabled": "keep",
    "factor_a": "factor_a_col",
    "factor_b": "factor_b_col",
    "fill_head": "filled",
    "formulas y_formula": "formula",
    "frame_line_width": "axes_linewidth",
    "from": "x_min start",
    "fwhm": "gamma",
    "gradient": "sequential",
    "graph_name name window": "graph graph_name name table band_table matrix graphs palette",
    "hide_inner_axes": "share_x",
    "id": "marker_id",
    "initial_values": "init_params",
    "k_per_hour": "rate_in_k_per_hour",
    "kind": "method",
    "kocks_mecking_plot": "plot_mode",
    "label title": "fit_label label",
    "label_col": "category_col",
    "label_rotation": "rotation",
    "lambda_val": "lambda",
    "line_style linestyle ls": "ls style",
    "line_width linewidth lw width": "lw width",
    "log_scale": "log",
    "major_x": "x_major",
    "major_y": "y_major",
    "markersize ms symbol_size": "ms symbol_size",
    "mask": "unmask",
    "max": "bin_max",
    "method post_hoc": "posthoc test",
    "min": "bin_min",
    "min_prominence": "prominence",
    "minor_x": "x_minor",
    "minor_y": "y_minor",
    "n_points points": "samples window",
    "norm_rect": "rect",
    "nperseg": "segment_len",
    "num_peaks peaks": "peak_count",
    "offset_percent": "offset",
    "order": "poly_order",
    "output_path": "path",
    "param": "sigma",
    "pass_type type": "filter_type mode",
    "filter_type": "mode",
    "percent normalize_100": "percent_100",
    "plot": "create_plot auto_plot",
    "plot_peaks": "plot_components",
    "position": "placement",
    "rates": "heating_rates",
    "response": "response_col",
    "right_y": "link_y",
    "rotation": "angle",
    "row_gap": "row_spacing",
    "separately": "only_column",
    "shape": "model",
    "shared": "shared_params",
    "shift": "shift_center",
    "spearman": "method",
    "spectrum_cols": "y_cols",
    "steps": "commands",
    "symbol_fill": "symbol_hollow",
    "symbol_type symbol_style marker": "marker symbol_style",
    "table": "band_table tables",
    "target_color": "color",
    "temps": "peak_temps",
    "text": "title",
    "title": "label",
    "to": "x_max end",
    "up_cols": "dos_cols",
    "url": "feed_url",
    "use_mle": "mle",
    "value_col": "col",
    "values": "data",
    "wavelength_nm energy_ev": "x_is_wavelength_nm",
    "wh_plot": "create_wh_plot",
    "with_labels": "header",
    "x": "x_col",
    "x_col": "k_col temp_col theta_col category_col",
    "x_column": "x_col",
    "x_expr": "x_formula",
    "x_gap_pct x_offset_pct": "x_offset",
    "x_title": "xlabel",
    "y1_col y_left": "y_left_col",
    "y2_col y_right": "y_right_col",
    "y_col": "y_cols r_col real_col",
    "y_cols": "cols band_cols r_cols",
    "y_expr": "y_formula",
    "y_gap_pct y_offset_pct": "y_offset",
    "y_title": "ylabel",
    "z_imag_col": "z_im_col",
    "z_real_col": "z_re_col",
    "zoom_rect": "x_min",
}

# Read by a handler that several methods share, but without effect on this one
NOT_FOR = {
    "analysis.fit_quantile": "method",
    "analysis.fit_robust": "tau",
    "graph.apply_series_scheme": "color label",
    "plot.box": "bins bin_size bin_min bin_max min max stacked overlay_pdf",
    "plot.violin": "bins bin_size bin_min bin_max min max stacked overlay_pdf notched whisker_mode",
    "plot.histogram": "graph layer notched whisker_mode show_points",
    "plot.stacked_bars": (  # styles of lines and points
        "alpha color label ls linestyle line_style lw linewidth line_width marker symbol_type symbol_style"
        " ms markersize symbol_size style symbol_skip symbol_hollow symbol_fill x_err_col"
    ),
}


def _curve_ranges(app, graph, skip=0):
    curves = app.call("graph.get_info", graph=graph)["layers"][0]["curves"][skip:]
    return {c["title"]: [c[k] for k in ("points", "x_min", "x_max", "y_min", "y_max")] for c in curves}


def _same_ranges(got, want, rel=1e-9):
    assert got.keys() == want.keys()
    for title, values in want.items():
        size = max(abs(v) for v in values[3:])
        assert got[title][:3] == pytest.approx(values[:3], rel=1e-12), title
        assert got[title][3:] == pytest.approx(values[3:], rel=0, abs=rel * size), title


def _logistic_data(n=60):
    rng = random.Random(5)
    x = [rng.gauss(0, 1) for _ in range(n)]
    return x, [float(v + rng.gauss(0, 1) > 0) for v in x]


def test_logistic_curves_survive_undo_and_reopen(torigraph_exe, tmp_path):
    x, y = _logistic_data()
    with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
        g = app.fit_logistic(_table(app, y=x, st=y), "y", "st")["graph"]
        want = _curve_ranges(app, g, skip=1)
        assert len(want) == 4
        assert len({tuple(v[3:]) for v in want.values()}) == 4  # probability, two limits, 0.5
        app.graph(g).set_title("later edit")
        app.undo()
        _same_ranges(_curve_ranges(app, g, skip=1), want)
        app.save_project(tmp_path / "l.sciprj")
        app.open_project(tmp_path / "l.sciprj", force=True)
        _same_ranges(_curve_ranges(app, g, skip=1), want)


def _far_line():
    rng = random.Random(1)
    x = [45000.0 + 10 * i for i in range(20)]
    return x, [-3.21987654 * v + 144900.123 + rng.gauss(0, 0.5) for v in x]


def _far_peak(second=False, base=0.0):
    rng = random.Random(3)
    x = [1560 + 0.5 * i for i in range(121)]

    def g(v, c, w, a):
        return a * math.exp(-4 * math.log(2) * ((v - c) / w) ** 2)

    return x, [
        20.123 + base * v + g(v, 1580.37, 4.2, 1234.5) + (g(v, 1601.66, 8, 500.7) if second else 0) + rng.gauss(0, 3)
        for v in x
    ]


# (data, fit): positions that are large compared with the width of what is there
FAR_FITS = {
    "line": (_far_line, lambda a, g: a.fit_linear(graph=g, curve=0)),
    "poly2": (_far_line, lambda a, g: a.fit_polynomial(2, graph=g, curve=0)),
    "poly3": (_far_line, lambda a, g: a.fit_polynomial(3, graph=g, curve=0)),
    "robust": (_far_line, lambda a, g: a.fit_robust(graph=g, curve=0)),
    "piecewise": (_far_line, lambda a, g: a.fit_piecewise(graph=g, curve=0)),
    "gauss": (_far_peak, lambda a, g: a.fit_nonlinear("Gauss", graph=g, curve=0)),
    "global": (_far_peak, lambda a, g: a.fit_global(graph=g, curves=[0, 1], model="Gauss")),
    "peak": (_far_peak, lambda a, g: a.analyze_peaks(graph=g, curve=0, max_peaks=1, baseline="none")),
    "two peaks": (
        lambda: _far_peak(True),
        lambda a, g: a.analyze_peaks(graph=g, curve=0, max_peaks=2, baseline="none"),
    ),
    "constant baseline": (
        lambda: _far_peak(True),
        lambda a, g: a.analyze_peaks(graph=g, curve=0, max_peaks=2, baseline="constant"),
    ),
    "linear baseline": (
        lambda: _far_peak(True, 0.5),
        lambda a, g: a.analyze_peaks(graph=g, curve=0, max_peaks=2, baseline="linear"),
    ),
}


@pytest.mark.parametrize("name", FAR_FITS)
def test_fit_curves_survive_undo_and_reopen(torigraph_exe, tmp_path, name):
    data, fit = FAR_FITS[name]
    x, y = data()
    with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
        g = app.plot_xy(_table(app, x=x, y=y, z=[0.5 * v for v in y]), "x", ["y", "z"], style="scatter").name
        fit(app, g)
        want = _curve_ranges(app, g, skip=2)
        assert want
        app.graph(g).set_title("later edit")
        app.undo()
        _same_ranges(_curve_ranges(app, g, skip=2), want)
        app.save_project(tmp_path / "f.sciprj")
        app.open_project(tmp_path / "f.sciprj", force=True)
        _same_ranges(_curve_ranges(app, g, skip=2), want)


def test_older_projects_draw_the_fit_curve_from_its_saved_points(torigraph_exe, tmp_path):
    # versions up to 1.1.0 wrote the parameters with 4 digits next to the correct points
    x, y = _far_line()
    path = tmp_path / "old.sciprj"
    with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as app:
        g = app.plot_xy(_table(app, x=x, y=y), "x", ["y"], style="scatter").name
        app.fit_linear(graph=g, curve=0)
        want = _curve_ranges(app, g, skip=1)
        app.save_project(path)
        text = path.read_bytes().decode("utf-8")
        old = re.sub(
            r"(?m)^([AB])=(-?[\d.]+(?:e[-+]\d+)?)(\r?)$",
            lambda m: f"{m[1]}={float(m[2]):.4g}{m[3]}",
            text,
        )
        assert len(old) < len(text) - 10  # both parameters
        path.write_bytes(old.encode("utf-8"))
        app.open_project(path, force=True)
        _same_ranges(_curve_ranges(app, g, skip=1), want)
        # and again after a second round
        app.save_project(path)
        app.open_project(path, force=True)
        _same_ranges(_curve_ranges(app, g, skip=1), want)


def test_printed_fit_results_have_the_digits_their_errors_need(torigraph_exe, tmp_path, monkeypatch):
    monkeypatch.setenv("TORIGRAPH_SETTINGS_INI", str(tmp_path / "settings.ini"))
    rng = random.Random(4)
    temp = [2.5 * i for i in range(25)]
    pos = [1580.46 + 2.3e-4 * v - 2.0e-4 * v * v + rng.gauss(0, 0.02) for v in temp]
    with tg.launch(exe_path=torigraph_exe, headless=True, language="en") as app:
        g = app.plot_xy(_table(app, T=temp, pos=pos), "T", ["pos"]).name
        res = app.fit_polynomial(2, graph=g, curve=0, show_legend=True)
        text = app.call("graph.inspect", graph=g)["layers"][0]["text_markers"][-1]["text"]
        a0 = re.search(r"a0 = (\S+) \+/- (\S+)", text)
        assert float(a0[1]) == pytest.approx(res["params"][0], abs=0.1 * res["errors"][0]), text
        assert float(a0[2]) == pytest.approx(res["errors"][0], rel=1e-2), text
        far, high = _far_line()
        for x, y, order in ((temp, pos, 2), (far, high, 1), (far, high, 2), (far, high, 3)):
            g = app.plot_xy(_table(app, x=x, y=y), "x", ["y"]).name
            res = app.fit_polynomial(order, graph=g, curve=0, show_legend=True)
            text = app.call("graph.inspect", graph=g)["layers"][0]["text_markers"][-1]["text"]
            line = re.sub(r"<sup>\d</sup>|X", "", text.splitlines()[0].split("=")[1]).replace(" ", "")
            c = [Fraction(v) for v in re.findall(r"[-+]?[\d.]+(?:e[-+]?\d+)?", line)]
            assert len(c) == order + 1, text
            worst = max(
                abs(sum((p - Fraction(q)) * Fraction(v) ** k for k, (p, q) in enumerate(zip(c, res["params"]))))
                for v in x
            )
            assert worst < 0.01 * (max(y) - min(y)), text


@pytest.mark.parametrize("flip", [False, True])
def test_logistic_odds_ratio_is_never_made_up(tg_app, flip):
    rng = random.Random(5)
    crack = [(0.2 + 2.0 * i / 59) * 1e-3 for i in range(60)]
    hit = [float(rng.random() < 1 / (1 + math.exp(-(v - 1.1e-3) / 0.25e-3))) for v in crack]
    if flip:
        hit = [1 - v for v in hit]
    fits = [
        tg_app.fit_logistic(_table(tg_app, a=[k * v for v in crack], hit=hit), "a", "hit") for k in (1, 1e3)
    ]
    beta = fits[1]["betas"][1]
    assert fits[0]["betas"][1] == pytest.approx(1e3 * beta, rel=1e-6)
    assert abs(fits[0]["betas"][1]) > 1000
    assert fits[1]["odds_ratios"] == [pytest.approx(math.exp(beta))]
    assert fits[0]["odds_ratios"] == [None], fits[0]
    assert "a" in " ".join(fits[0]["notes"]) and not fits[1].get("notes")
    big, small = (tg_app.table(f["table"]).get_data_dict() for f in fits)
    for name in ("Odds_Ratio", "OR_95CI_Low", "OR_95CI_High"):
        assert big[name][1] is None or math.isnan(big[name][1]), big
        assert small[name][1] > 0
    text = tg_app.call("graph.inspect", graph=fits[0]["graph"])["layers"][0]["text_markers"][-1]["text"]
    assert "e+217" not in text and "e-218" not in text and "ln OR(a)" in text, text
    # groups that the predictor separates have no odds ratio in any unit
    res = tg_app.fit_logistic(_table(tg_app, a=crack, hit=[(i > 29) != flip for i in range(60)]), "a", "hit")
    assert res["convergence_message"] and not res.get("notes"), res


@pytest.mark.parametrize("baseline", ["none", "constant", "linear", "als"])
def test_peak_baseline_is_the_height_under_the_peak(tg_app, baseline):
    rng = random.Random(5)
    x = [0.05 * i for i in range(201)]
    y = [300 + 5 * v + 100 * math.exp(-4 * math.log(2) * ((v - 4) / 1.2) ** 2) + rng.gauss(0, 0.5) for v in x]
    g = tg_app.plot_xy(_table(tg_app, x=x, y=y), "x", ["y"]).name
    res = tg_app.analyze_peaks(graph=g, curve=0, max_peaks=1, baseline=baseline, create_summary=True)
    want = 320 if baseline in ("linear", "als") else 325  # a constant lies in the middle of the slope
    assert res["peaks"][0]["baseline"] == pytest.approx(want, abs=8), res
    summary = tg_app.table(res["summary_table"]).get_data_dict()
    assert summary["y0"][0] == pytest.approx(res["peaks"][0]["baseline"])


@pytest.mark.parametrize("formula", ["a*log(x)+b", "a/x+b", "log(x-5)*a+b"])
def test_global_fit_without_a_model_value_is_not_converged(tg_app, formula):
    x = [float(i) for i in range(11)]
    y = [3 * math.log(v) + 5 if v else 1.0 for v in x]
    g = tg_app.plot_xy(_table(tg_app, x=x, a=y, b=[v + 2 for v in y]), "x", ["a", "b"]).name
    before = _curve_ranges(tg_app, g)
    single = tg_app.fit_nonlinear(formula=formula, param_names=["a", "b"], graph=g, curve=0)
    res = tg_app.fit_global(graph=g, curves=[0, 1], formula=formula, param_names=["a", "b"])
    assert not single["ok"] and not single["converged"]
    assert not res["ok"] and not res["converged"], res
    assert res["convergence_message"] and res["notes"] == [single["convergence_message"]]
    assert _curve_ranges(tg_app, g) == before
    # the same model on the points where it has a value
    g = tg_app.plot_xy(_table(tg_app, x=x[6:], a=y[6:], b=[v + 2 for v in y[6:]]), "x", ["a", "b"]).name
    res = tg_app.fit_global(graph=g, curves=[0, 1], formula=formula, param_names=["a", "b"])
    assert res["ok"] and res["converged"], res


def _kinked(n, knots, slopes, noise=0.2):
    rng = random.Random(1)
    x = [0.001 * i for i in range(n)]
    xs = x[-1]
    y = []
    for v in x:
        s = slopes[0] * v
        for k, a, b in zip(knots, slopes, slopes[1:]):
            s += (b - a) * max(0.0, v - k * xs)
        y.append(10 * s / xs + noise * rng.gauss(0, 1))
    return x, y


@pytest.mark.parametrize("n", [1500, 20000])
@pytest.mark.parametrize("knots", [(0.4,), (0.3, 0.7)])
def test_piecewise_fit_of_a_long_record(tg_app, n, knots):
    x, y = _kinked(n, knots, (2, 0.5, 3))
    t = _table(tg_app, X=x, Y=y)
    start = time.perf_counter()
    res = tg_app.fit_piecewise(segments=len(knots) + 1, table=t, x_col="X", y_col="Y", annotate=False)
    took = time.perf_counter() - start
    assert res["converged"], res
    for got, want, se in zip(res["breakpoints_x"], knots, res["breakpoints_x_se"]):
        assert 0 < se < 0.01 * x[-1]
        assert abs(got - want * x[-1]) < 5 * se, res
    assert took < 6 or len(knots) == 2 and took < 20, took


def test_piecewise_fit_of_a_long_exact_record(tg_app):
    x, y = _kinked(5000, (0.41234,), (2, 0.5), noise=0)
    res = tg_app.fit_piecewise(table=_table(tg_app, X=x, Y=[1e6 + v for v in y]), x_col="X", y_col="Y")
    assert res["breakpoint"] == pytest.approx(0.41234 * x[-1], rel=1e-7), res


def test_model_comparison_gives_up_on_a_model_that_does_not_converge(tg_app):
    x, y = _kinked(10000, (0.4,), (2, 0.5))
    start = time.perf_counter()
    res = tg_app.compare_models(table=_table(tg_app, X=x, Y=y), x_col="X", y_col="Y")
    took = time.perf_counter() - start
    rows = {r["Model"]: r for r in res["comparison"]["data"]}
    assert rows.keys() == {"ExpDec1", "ExpDec2"} and res["best_model"] == "ExpDec1"
    assert took < 25, took
    # a decay: two models that fit it, one that creeps along a valley without end
    rng = random.Random(2)
    y = [2 + 5 * math.exp(-v / 0.5) + 3 * math.exp(-v / 3) + 0.05 * rng.gauss(0, 1) for v in x]
    start = time.perf_counter()
    res = tg_app.compare_models(
        table=_table(tg_app, X=x, Y=y), x_col="X", y_col="Y", models=["Gauss", "ExpDec1", "ExpDec2"]
    )
    took = time.perf_counter() - start
    rows = {r["Model"]: r for r in res["comparison"]["data"]}
    assert res["best_model"] == "ExpDec2"
    assert rows["ExpDec2"]["RSS"] == pytest.approx(25, rel=0.05)
    assert rows["ExpDec2"]["Convergence"] == rows["ExpDec1"]["Convergence"] != rows["Gauss"]["Convergence"]
    assert took < 30, took


def parameters_read_by_the_server():
    """The parameter names that the handler of each RPC method reads, from the C++ sources."""
    sources = [
        f.read_text(encoding="utf-8")
        for f in sorted((Path(__file__).parents[2] / "libscidavis/src").glob("PythonAutomationServer*.cpp"))
    ]
    key = re.compile(
        r'\bparams\s*(?:,|\.(?:value|contains)\()\s*QStringLiteral\(\s*"(\w+)"\s*\)'
    )
    # Local functions that read the parameter whose name they are given
    by_name = re.compile(
        r"\bauto (\w+) = \[[^\]]*\]\([^)]*\bconst QString &(\w+)\) \{(?=[^{}]*\bparams\.(?:value|contains)\(\2\))"
    )
    # Functions that read parameters for several methods, and what they read
    helper = re.compile(r"\n[\w:<>&* ]*?\b(\w+)\([^;{}]*QJsonObject &params\b[^;{}]*\)\n\{\n.*?\n\}", re.S)
    bodies = {
        m.group(1): m.group(0).split("\n{", 1)[1]
        for text in sources
        for m in helper.finditer(text)
        if not m.group(1).startswith(("dispatch", "validateParams"))
    }

    def keys(body, seen=()):
        found = set(key.findall(body))
        for name, _ in by_name.findall(body):
            found |= set(re.findall(rf'\b{name}\([^;]*?QStringLiteral\("(\w+)"\)\)', body))
        for name in set(bodies) - set(seen):
            if re.search(rf"\b{name}\([^;]*?\bparams\b", body):
                found |= keys(bodies[name], (*seen, name))
        return found

    read = {}
    for text in sources:
        for m in re.finditer(r"\n    if \((method ==[^{]*)\) \{\n.*?\n    \}", text, re.S):
            for method in re.findall(r'"(\w+\.\w+)"', m.group(1)):
                read.setdefault(method, set()).update(keys(m.group(0)))
    return read


def test_describe_api_lists_every_parameter(tg_app):
    read = parameters_read_by_the_server()
    documented = {m["method"]: {p["name"] for p in m["params"]} for m in tg_app.describe_api()["methods"]}
    assert len(set(read) & set(documented)) > 200
    missing = {}
    for method in sorted(set(read) & set(documented)):
        known = documented[method]
        for name in sorted(read[method] - known - set(NOT_FOR.get(method, "").split())):
            other = {v for k, vs in ALIASES.items() if name in k.split() for v in vs.split()}
            if not other & known:
                missing.setdefault(method, []).append(name)
    assert not missing


def _xrd(app):
    x = [round(30 + 0.02 * i, 4) for i in range(3001)]

    def g(v, c, h, w):
        return h * math.exp(-4 * math.log(2) * ((v - c) / w) ** 2)

    peaks = [(38.47, 5000, 0.15), (44.72, 2300, 0.15), (65.10, 1400, 0.17), (78.23, 1500, 0.18)]
    return peaks, _table(app, X=x, Sum=[200 + sum(g(v, *p) for p in peaks) for v in x], One=[
        200 + g(v, 44.72, 2300, 0.10) for v in x
    ])


def test_drawn_fit_reaches_the_height_of_narrow_peaks(tg_app):
    peaks, t = _xrd(tg_app)
    g = tg_app.plot_xy(t, "X", ["Sum"], style="line")
    tg_app.analyze_peaks(graph=g.name, peak_count=4, baseline="constant")
    curves = g.info()["layers"][0]["curves"][1:]
    assert len(curves) == 5
    for c, height in zip(curves, [5000, *(p[1] for p in peaks)]):
        assert c["y_max"] - c["y_min"] == pytest.approx(height, rel=0.015), c["title"]
    g = tg_app.plot_xy(t, "X", ["Sum"], style="line")
    tg_app.batch_peaks(graph=g.name)
    assert g.info()["layers"][0]["curves"][1]["y_max"] == pytest.approx(5200, rel=0.015)
    for kw in ({"model": "Gauss"}, {"formula": "y0+h*exp(-((x-c)/s)^2)", "param_names": ["y0", "h", "c", "s"],
                                    "init_params": {"y0": 190, "h": 2000, "c": 44.7, "s": 0.07}}):
        g = tg_app.plot_xy(t, "X", ["One"], style="line")
        assert tg_app.fit_nonlinear(graph=g, points=50, **kw)["converged"]
        assert g.info()["layers"][0]["curves"][1]["y_max"] == pytest.approx(2500, rel=0.015)


RESULT_CURVES = {
    "average": lambda app, g: app.average_curves(g),
    "a_minus_b": lambda app, g: app.curve_eval(graph=g.name, curve_a=0, curve_b=1, op="subtract"),
    "normalize": lambda app, g: app.normalize_curve(graph=g.name, curve=0),
    "gaussian": lambda app, g: app.smooth(graph=g.name, curve=0, method="gaussian"),
    "derivative": lambda app, g: app.savgol_derivative(graph=g.name, curve=0),
    "iir": lambda app, g: app.iir_filter(graph=g.name, curve=0, cutoff=2),
    "hilbert": lambda app, g: app.envelope(graph=g.name, curve=0),
    "peak_envelope": lambda app, g: app.envelope(graph=g.name, curve=0, method="peak", plot_lower=True),
    "wavelet": lambda app, g: app.wavelet_denoise(graph=g.name, curve=0),
    "decimate": lambda app, g: app.decimate(graph=g.name, curve=0),
    "fsd": lambda app, g: app.fsd(graph=g.name, curve=0),
}


@pytest.mark.parametrize("name", RESULT_CURVES)
def test_result_curve_leaves_the_axis_titles(tg_app, name):
    x = [0.1 * i for i in range(101)]
    tables = [
        tg_app.create_table(
            {"ひずみ": x, "応力": [100 * math.sqrt(v) + k + math.sin(v) for v in x]},
            units={"ひずみ": "%", "応力": "MPa"},
            designations={"ひずみ": "X", "応力": "Y"},
        )
        for k in range(3)
    ]
    g = tg_app.plot_xy(tables[0], "ひずみ", ["応力"], style="line")
    for t in tables[1:]:
        g.add_curve(t, "応力", "ひずみ", style="line")

    def titles():
        axes = g.info()["layers"][0]["axes"]
        return axes["x"]["title"], axes["y"]["title"]

    assert titles() == ("ひずみ / %", "応力 / MPa")
    RESULT_CURVES[name](tg_app, g)
    assert len(g.info()["layers"][0]["curves"]) > 3
    assert titles() == ("ひずみ / %", "応力 / MPa")


def _impulse_sigma(app, t, **kw):
    res = app.smooth(method="gaussian", table=t, x_col="X", y_col="Y", **kw)
    y = app.table(res["table"]).get_column(1)
    return math.sqrt(sum(v * (i - 200) ** 2 for i, v in enumerate(y)) / sum(y)), res.get("notice")


def test_gaussian_smoothing_applies_sigma(tg_app):
    t = _table(tg_app, X=range(401), Y=[float(i == 200) for i in range(401)])
    for sigma in (1, 2, 5, 10, 40):
        width, notice = _impulse_sigma(tg_app, t, sigma=sigma)
        assert width == pytest.approx(sigma, rel=0.005) and not notice, sigma
    width, notice = _impulse_sigma(tg_app, t, sigma=10, window=81)
    assert width == pytest.approx(10, rel=0.005) and not notice
    width, notice = _impulse_sigma(tg_app, t, sigma=10, window=7)  # as asked for, but told
    assert width < 2 and "10" in notice
    assert not _impulse_sigma(tg_app, t)[1] and not _impulse_sigma(tg_app, t, window=7)[1]


def test_lowess_applies_a_small_span(tg_app):
    # The local lines through 1 % of 1000 points follow a wave with a period of 40 points
    y = [math.sin(2 * math.pi * i / 40) for i in range(1000)]
    t = _table(tg_app, X=range(1000), Y=y)
    amplitude = {}
    for span in (0.01, 0.02):
        g = tg_app.plot_xy(t, "X", ["Y"], style="line")
        tg_app.smooth(method="lowess", graph=g.name, curve=0, span=span)
        amplitude[span] = g.info()["layers"][0]["curves"][1]["y_max"]
    assert amplitude[0.01] > 0.94 > amplitude[0.02] + 0.05


def _fit(app, y, formula, names, **kw):
    """fit_nonlinear on x = 1..12."""
    x = list(range(1, 13))
    t = _table(app, X=x, Y=[y(v) for v in x])
    return app.fit_nonlinear(
        formula=formula, param_names=names, table=t, x_col="X", y_col="Y", plot_curve=False, **kw
    )


@pytest.mark.parametrize("names", [("E", "c"), ("e", "c"), ("E", "e")])
def test_fit_parameter_named_like_the_constant_e(tg_app, names):
    m, c = names
    res = _fit(tg_app, lambda x: 70 * x + 3 + 0.1 * (-1) ** x, f"{m}*x+{c}", list(names))
    assert res["converged"], res
    assert res["params"][m] == pytest.approx(70, rel=1e-2)
    assert res["params"][c] == pytest.approx(3, abs=0.2)


@pytest.mark.parametrize(
    "bad",
    [
        {"constraints": "a/b=2"},
        {"constraints": "a=wX"},
        {"constraints": "a>b"},
        {"constraints": ["a=2*b"]},
        {"bounds": {"a": 2}},
        {"bounds": {"a": [1]}},
        {"bounds": {"a": ["0", 5]}},
        {"bounds": [[0, 5], [0, 5]]},
        {"init_params": {"a": "3.1"}},
        {"init_params": ["1", 2]},
        {"fixed": {"a": 2.5}},
    ],
)
def test_fit_nonlinear_refuses_settings_it_cannot_read(tg_app, bad):
    with pytest.raises(tg.RpcError) as err:
        # client.call() directly: the SDK converts "fixed" to booleans
        x = list(range(1, 13))
        t = _table(tg_app, X=x, Y=[2 * v + 1 for v in x])
        tg_app.call(
            "analysis.fit_nonlinear",
            formula="a*x+b",
            param_names=["a", "b"],
            table=t,
            x_col="X",
            y_col="Y",
            plot_curve=False,
            **bad,
        )
    assert err.value.code == -32602
    assert next(iter(bad)) in str(err.value)


def test_fit_nonlinear_settings_that_are_valid(tg_app):
    kw = {"y": lambda x: 2.1 * x + 1 + 0.1 * (-1) ** x, "formula": "a*x+b", "names": ["a", "b"]}
    res = _fit(tg_app, constraints="a=2*b", **kw)
    assert res["converged"] and res["params"]["a"] == pytest.approx(2 * res["params"]["b"])
    free = _fit(tg_app, **kw)["params"]
    open_side = _fit(tg_app, bounds={"a": [None, 9], "b": None}, init_params={"a": 1, "b": None}, **kw)
    assert open_side["params"] == pytest.approx(free, rel=1e-4)


def test_failed_fit_names_the_reason(tg_app):
    x = [0, 1, 2, 3, 4, 5]
    t = _table(tg_app, X=x, Y=[1 + v for v in x])
    res = tg_app.fit_nonlinear("Logarithm", table=t, x_col="X", y_col="Y", plot_curve=False)
    assert not res["converged"] and not res["ok"]
    assert res["convergence_message"]
    assert any("x = 0" in note for note in res["notes"]), res


@pytest.mark.parametrize("centre", [(3, -1), (-3, -1), (-3, 1)])
def test_implicit_odr_custom_formula_keeps_the_sign_of_its_parameters(tg_app, centre):
    rng = random.Random(8)
    angle = [0.3 * i for i in range(21)]
    t = _table(
        tg_app,
        X=[centre[0] + 5 * math.cos(v) + rng.gauss(0, 0.01) for v in angle],
        Y=[centre[1] + 5 * math.sin(v) + rng.gauss(0, 0.01) for v in angle],
    )
    res = tg_app.fit_implicit_odr(
        "custom",
        table=t,
        x_col="X",
        y_col="Y",
        formula="(x-a)^2+(y-b)^2-r^2",
        param_names=["a", "b", "r"],
        initial_values={"a": centre[0] + 0.5, "b": centre[1] - 0.5, "r": 4},
    )
    assert res["converged"], res
    assert res["params"] == pytest.approx({"a": centre[0], "b": centre[1], "r": 5}, abs=0.02)


def test_implicit_odr_line_with_negative_slope(tg_app):
    x = list(range(10))
    t = _table(tg_app, X=x, Y=[-2 * v + 5 + 0.01 * (-1) ** v for v in x])
    res = tg_app.fit_implicit_odr(
        "custom",
        table=t,
        x_col="X",
        y_col="Y",
        formula="y-a*x-b",
        param_names=["a", "b"],
        initial_values={"a": -1, "b": 1},
    )
    assert res["params"] == pytest.approx({"a": -2, "b": 5}, abs=0.02)


GAS_R = 8.314462618


def _tds_table(app, name, step):
    """Noise-free desorption peaks for Ea = 100 kJ/mol at 100, 200, 400 and 800 K/h."""
    ea = 1e5 / GAS_R
    a = (200 / 3600) * ea / 400**2 * math.exp(ea / 400)
    temps = [30 + step * i for i in range(int(250 / step) + 1)]
    data = {"T": temps}
    peaks = []
    for rate in (100, 200, 400, 800):
        lo, hi = 250.0, 700.0
        for _ in range(100):
            mid = 0.5 * (lo + hi)
            if rate / 3600 * ea / mid**2 > a * math.exp(-ea / mid):
                lo = mid
            else:
                hi = mid
        peaks.append(lo)
        data[f"F{rate}"] = [math.exp(-(((v + 273.15 - lo) / 25) ** 2) / 2) for v in temps]
    return app.create_table(data=data, name=name), peaks


@pytest.mark.parametrize("step", [1, 5, 10])
def test_kissinger_peak_is_not_bound_to_the_sampling_grid(tg_app, step):
    t, peaks = _tds_table(tg_app, f"Tds{step}", step)
    res = tg_app.analyze_kissinger(
        t, temp_col="T", heating_rates=[100, 200, 400, 800], y_cols=[1, 2, 3, 4], rate_in_k_per_hour=True, plot=False
    )
    assert sorted(res["peak_temps_k"]) == pytest.approx(peaks, abs=0.2)
    assert res["ea_kj_mol"] == pytest.approx(100, abs=1)


def _rates_table(app, name, unit, temps=(200, 250, 300, 350, 400, 450), column="T"):
    kelvin = [v if unit in ("K", "kelvin") else v + 273.15 for v in temps]
    t = app.create_table(
        data={column: list(map(float, temps)), "k": [1e13 * math.exp(-1.2e5 / (GAS_R * v)) for v in kelvin]}, name=name
    )
    if unit:
        t.set_meta(column, units=unit)
    return t


@pytest.mark.parametrize("unit", ["°C", "℃", "degC", "C", "K", "kelvin"])
def test_arrhenius_takes_the_temperature_unit_of_the_column(tg_app, unit):
    t = _rates_table(tg_app, "ArrUnit", unit)
    res = tg_app.arrhenius(t, "T", "k")
    assert res["ea_kj_mol"] == pytest.approx(120, abs=0.01)
    assert res["temp_in_celsius"] is (unit not in ("K", "kelvin"))
    forced = tg_app.arrhenius(t, "T", "k", temp_in_celsius=False)
    assert forced["temp_in_celsius"] is False
    if unit not in ("K", "kelvin"):
        assert forced["ea_kj_mol"] < 60  # the caller's word counts


def test_arrhenius_without_a_unit_is_kelvin_and_reports_left_out_rows(tg_app):
    temps = [400.0, 450.0, 500.0, 550.0, 600.0]
    rates = [1e13 * math.exp(-1.2e5 / (GAS_R * v)) for v in temps]
    rates[2] = -1.0
    t = tg_app.create_table(data={"T": temps, "k": rates}, name="ArrK")
    res = tg_app.arrhenius(t, "T", "k")
    assert res["temp_in_celsius"] is False
    assert res["ea_kj_mol"] == pytest.approx(120, abs=0.01)
    assert any("1" in note and "5" in note for note in res["notes"]), res


def test_kissinger_takes_kelvin_from_the_unit_of_the_column(tg_app):
    peaks = [385.51, 405.12, 423.63, 429.35]
    t = tg_app.create_table(data={"rate": [1.0, 5.0, 20.0, 30.0], "Tp": peaks}, name="KisK")
    want = tg_app.analyze_kissinger(t, "rate", "Tp", temp_in_celsius=False, plot=False)["ea_kj_mol"]
    as_celsius = tg_app.analyze_kissinger(t, "rate", "Tp", plot=False)["ea_kj_mol"]
    assert as_celsius > 1.5 * want  # no unit: degrees Celsius, as documented
    t.set_meta("Tp", units="K")
    res = tg_app.analyze_kissinger(t, "rate", "Tp", plot=False)
    assert res["ea_kj_mol"] == pytest.approx(want) and res["temp_in_celsius"] is False
    forced = tg_app.analyze_kissinger(t, "rate", "Tp", temp_in_celsius=True, plot=False)
    assert forced["ea_kj_mol"] == pytest.approx(as_celsius)

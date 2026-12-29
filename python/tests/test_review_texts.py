"""Regression tests for reviewed defects in the texts of a figure (legend, labels, names)."""

from __future__ import annotations

import math

import pytest

import torigraph as tg

pytestmark = pytest.mark.app


@pytest.fixture(params=["en", "ja"])
def app(request, torigraph_exe):
    with tg.launch(exe_path=str(torigraph_exe), headless=True, language=request.param) as a:
        yield a


def _state(g):
    layer = g.info()["layers"][0]
    return layer["legend_text"], [c["title"] for c in layer["curves"]]


def _peak_graph(app):
    app.new_project(force=True)
    x = [0.25 * i for i in range(41)]
    y = [3 * math.exp(-((v - 5) ** 2) / 2) + 0.1 + 0.01 * math.sin(9 * v) for v in x]
    t = app.create_table({"x": x, "a": y, "ex": [0.1] * 41, "ey": [0.1] * 41}, name="T")
    return app.plot_xy(t, x_col="x", y_cols=["a"])


FITS = {
    "linear": lambda app, g, **k: app.fit_linear(graph=g.name, curve=0, **k),
    "polynomial": lambda app, g, **k: app.fit_polynomial(graph=g.name, curve=0, order=3, **k),
    "nonlinear": lambda app, g, **k: app.fit_nonlinear(graph=g.name, curve=0, model="Gaussian", **k),
    "peaks": lambda app, g, **k: app.analyze_peaks(graph=g.name, curve=0, **k),
}


def test_redo_of_a_fit_brings_back_its_label(app):
    wrong = []
    for name, fit in FITS.items():
        for kwargs in ({"label": "My fit <i>y</i>"}, {}):
            g = _peak_graph(app)
            before = _state(g)
            fit(app, g, **kwargs)
            fitted = _state(g)
            assert fitted != before, name
            if kwargs:
                assert kwargs["label"] in fitted[0], name
            g.undo()
            if _state(g) != before:
                wrong.append((name, kwargs, "undo", _state(g)))
            g.redo()
            if _state(g) != fitted:
                wrong.append((name, kwargs, "redo", fitted, _state(g)))
    assert not wrong, wrong


def test_legend_follows_a_long_column_name(app, tmp_path):
    names = ("Precipitate diameter, <i>d</i><sub>eq</sub> (T73)",
             "2024-T3 (solution treated at 495 °C, water quenched, naturally aged)")
    for name in names:
        app.new_project(force=True)
        t = app.create_table({"x": [1.0, 2, 3], "a": [1.0, 2, 3], "b": [2.0, 3, 5]}, name="T")
        t.set_meta("a", long_name="7075-T6")
        t.set_meta("b", long_name="7075-T73")
        g = app.plot_xy(t, x_col="x", y_cols=["a", "b"])
        t.set_meta("b", long_name=name)
        assert _state(g)[0].strip().split("\n") == ["\\c{1}7075-T6", "\\c{2}" + name]
        path = str(tmp_path / "names.sciprj")
        app.save_project(path)
        app.open_project(path)
        t, g = app.table("T"), app.graph(g.name)
        assert _state(g)[0].strip().split("\n") == ["\\c{1}7075-T6", "\\c{2}" + name]
        t.set_meta("b", long_name=name + " II")
        assert _state(g)[0].strip().split("\n")[1] == "\\c{2}" + name + " II"


def test_label_is_given_to_the_fitted_curve(app):
    """Not to a peak, the baseline or the limit of a band."""
    x = [0.25 * k for k in range(80)]
    y = [1 + 5 * math.exp(-((v - 7) ** 2) / 2) + 4 * math.exp(-((v - 14) ** 2) / 3) for v in x]
    z = [2 * v + 1 + 0.1 * math.sin(7 * v) for v in x]
    t = app.create_table({"x": x, "y": y, "z": z}, name="T")
    g = app.plot_xy(t, x_col="x", y_cols="y")
    app.call("analysis.analyze_peaks", graph=g.name, num_peaks=2, fit_label="Sum of peaks")
    lines = _state(g)[0].strip().split("\n")
    assert [s for s in lines if "Sum of peaks" in s] and [s for s in lines if "Peak 1" in s], lines
    assert [s for s in lines if "Peak 2" in s], lines
    for method, extra in (("analysis.fit_linear", {}), ("analysis.fit_polynomial", {"order": 2})):
        g = app.plot_xy(t, x_col="x", y_cols="z")
        for label in ("First", "Second"):
            app.call(method, graph=g.name, conf_band=True, pred_band=True, fit_label=label, **extra)
        text = _state(g)[0]
        assert "First" in text and "Second" in text, (method, text)


def test_label_of_a_peak_fit_survives_reopening(app, tmp_path):
    g = _peak_graph(app)
    FITS["peaks"](app, g, label="My peaks")
    fitted = _state(g)
    path = str(tmp_path / "peaks.sciprj")
    app.save_project(path)
    app.open_project(path)
    assert _state(app.graph(g.name)) == fitted

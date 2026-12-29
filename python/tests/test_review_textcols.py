"""Regression tests for reviewed defects: text columns as data of an analysis, options of the
analyses that were ignored without a message, and the unit of temperature columns."""

from __future__ import annotations

import math

import pytest

import torigraph as tg

pytestmark = pytest.mark.app

X = [float(10 * i) for i in range(1, 13)]
Y = [2.0 * x + 1.0 + 0.05 * (-1) ** i for i, x in enumerate(X)]


def _line(xs, ys):
    """Slope and intercept of the least squares line."""
    n = len(xs)
    mx, my = sum(xs) / n, sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    return slope, my - slope * mx


def _graphs(app):
    return {w["name"] for w in app.list_windows() if w["type"] == "MultiLayer"}


def _curve(graph, name, layer=0):
    curves = graph.info()["layers"][layer]["curves"]
    return next(c for c in curves if name in c["title"])


@pytest.fixture
def text_table(tg_app):
    """X and Y with one cell that is no number (y: row 5, xt: row 8), the numbers as text."""
    y = [repr(v) for v in Y]
    y[4] = "n.d."
    xt = [repr(v) for v in X]
    xt[7] = "?"
    return tg_app.create_table(data={"x": X, "yt": y, "xt": xt, "y": Y, "names": [f"s{i}" for i in range(12)]})


def _without(values, *rows):
    return [v for i, v in enumerate(values) if i not in rows]


# ---- text columns (R11-mistakes-2, R11-masks-4) --------------------------------------------------


@pytest.mark.parametrize("x_col, y_col, left_out", [("x", "yt", (4,)), ("xt", "y", (7,)), ("xt", "yt", (4, 7))])
def test_fit_reads_the_numbers_of_text_columns(tg_app, text_table, x_col, y_col, left_out):
    slope, intercept = _line(_without(X, *left_out), _without(Y, *left_out))
    r = tg_app.fit_linear(table=text_table, x_col=x_col, y_col=y_col)
    assert r["n"] == 12 - len(left_out)
    assert r["slope"] == pytest.approx(slope, rel=1e-9)
    assert r["intercept"] == pytest.approx(intercept, rel=1e-6)
    told = " ".join(r["warnings"])
    assert ("'n.d.'" in told) == (4 in left_out) and ("'?'" in told) == (7 in left_out)
    # the points are drawn where the fit read them, and a second call uses the same graph
    c = _curve(tg.client.GraphProxy(tg_app, r["graph"]), f"_{y_col}")
    assert (c["y_min"], c["y_max"]) == pytest.approx((min(_without(Y, *left_out)), max(_without(Y, *left_out))))
    assert tg_app.fit_linear(table=text_table, x_col=x_col, y_col=y_col)["graph"] == r["graph"]


def test_other_analyses_read_the_numbers_of_text_columns(tg_app, text_table):
    a = dict(table=text_table, x_col="x", y_col="yt")
    slope, intercept = _line(_without(X, 4), _without(Y, 4))
    p = tg_app.fit_polynomial(1, **a)
    assert p["params"] == pytest.approx([intercept, slope], rel=1e-6)
    n = tg_app.fit_nonlinear(formula="a*x+b", param_names=["a", "b"], **a)
    assert n["params"]["a"] == pytest.approx(slope, rel=1e-4)
    area = sum((x1 - x0) * (y0 + y1) / 2 for x0, x1, y0, y1 in zip(
        _without(X, 4), _without(X, 4)[1:], _without(Y, 4), _without(Y, 4)[1:]))
    assert tg_app.integrate_curve(**a)["area"] == pytest.approx(area)
    r = tg_app.fit_robust(**a)
    assert r["slope"] == pytest.approx(slope, rel=1e-3)
    y = tg_app.fit_york(**a)
    assert y["slope"] == pytest.approx(slope, rel=1e-3)


def test_methods_with_two_or_more_columns_read_text(tg_app):
    x = [0.1 * i for i in range(200)]
    peak = [10 * math.exp(-(((v - 8.0) / 0.7) ** 2)) for v in x]
    wave = [math.sin(v) for v in x]

    def text(values):  # a column of numbers alone would become a numeric one
        return [repr(v) for v in values] + ["?"]

    t = tg_app.create_table(data={"x": x + [None], "p": peak + [None], "w": wave + [None], "xt": text(x),
                                  "pt": text(peak), "wt": text(wave), "names": [f"s{i}" for i in range(201)]})
    for x_col in ("x", "xt"):
        rows = tg_app.batch_peaks(t, x_col, ["pt", "p"])["summary"]["data"]
        assert [r["Center"] for r in rows] == pytest.approx([8.0, 8.0], abs=1e-3), x_col

    def coherence(a, b, x_col="x"):
        name = tg_app.call("signal.coherence", table=t.name, x_col=x_col, y1_col=a, y2_col=b, nperseg=32)["table"]
        return tg_app.table(name).get_data_dict()

    assert coherence("pt", "wt", "xt") == coherence("p", "w")
    for bad in (("names", "w"), ("p", "w", "names")):
        with pytest.raises(tg.ToriGraphError, match="'names'"):
            coherence(*bad)
    drawn = tg_app.plot_xy(t, "xt", ["p", "w"])
    for method in ("curvemath.average_curves", "analysis.fit_global", "curvemath.eval"):
        with pytest.raises(tg.ToriGraphError, match="'xt'.*set_meta"):
            tg_app.call(method, graph=drawn.name, **({} if method != "analysis.fit_global" else {"model": "Linear"}))


@pytest.mark.parametrize("x_col, y_col", [("x", "names"), ("names", "y")])
def test_text_column_without_numbers_is_refused(tg_app, text_table, x_col, y_col):
    before = _graphs(tg_app)
    with pytest.raises(tg.ToriGraphError, match="'names'"):
        tg_app.fit_linear(table=text_table, x_col=x_col, y_col=y_col)
    assert _graphs(tg_app) == before


@pytest.mark.filterwarnings("ignore:Column 'yt'")
def test_curve_drawn_by_row_number(tg_app, text_table):
    """A graph that shows text by row number: Y or numbers in X are refused, names get a note."""
    g = tg_app.plot_xy(text_table, "x", ["y", "yt"])
    with pytest.raises(tg.ToriGraphError, match="'yt'.*set_meta"):
        tg_app.fit_linear(graph=g, curve="yt")
    assert tg_app.fit_linear(graph=g, curve="y")["slope"] == pytest.approx(_line(X, Y)[0])
    g = tg_app.plot_xy(text_table, "xt", "y")
    with pytest.raises(tg.ToriGraphError, match="'xt'.*set_meta"):
        tg_app.integrate_curve(graph=g)
    g = tg_app.plot_xy(text_table, "names", "y")
    r = tg_app.fit_linear(graph=g)
    assert r["slope"] == pytest.approx(10 * _line(X, Y)[0])
    assert "'names'" in " ".join(r["warnings"])


def test_plot_tells_that_text_y_is_drawn_by_row_number(tg_app, text_table):
    with pytest.warns(UserWarning, match="'yt'.*set_meta"):
        tg_app.plot_xy(text_table, "x", ["y", "yt"])


def test_text_numbers_survive_saving_copying_and_edits(tg_app, text_table, tmp_path):
    r = tg_app.fit_linear(table=text_table, x_col="xt", y_col="yt")
    want = _curve(tg.client.GraphProxy(tg_app, r["graph"]), "_yt")
    script = tg_app.call("graph.to_python", graph=r["graph"])["code"]
    assert "文字列の列から読んだ数値" in script  # a plot of these columns shows categories
    copy = tg.client.GraphProxy(tg_app, tg_app.call("app.clone_window", name=r["graph"])["name"])
    c = _curve(copy, "_yt")
    keys = ("points", "x_min", "x_max", "y_min", "y_max")
    assert [c[k] for k in keys] == [want[k] for k in keys]
    text_table.set_cell(0, "yt", "1000")
    for name in (r["graph"], copy.name):
        assert _curve(tg.client.GraphProxy(tg_app, name), "_yt")["y_max"] == 1000.0
    text_table.set_cell(0, "yt", repr(Y[0]))
    path = tmp_path / "text.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path))
    g = tg.client.GraphProxy(tg_app, r["graph"])
    c = _curve(g, "_yt")
    assert [c[k] for k in keys] == [want[k] for k in keys]
    again = tg_app.fit_linear(graph=g, curve="yt")
    assert again["slope"] == pytest.approx(r["slope"])


# ---- surface fit (R11-masks-3) -------------------------------------------------------------------


def test_surface_fit_reads_text_columns(tg_app):
    x, y = [float(i % 4) for i in range(16)], [float(i // 4) for i in range(16)]
    z = [repr(3 * a + 0.5 * b + 2) for a, b in zip(x, y)]
    z[5] = "n.d."
    t = tg_app.create_table(data={"X": x, "Y": y, "Z": z, "names": [f"s{i}" for i in range(16)]})
    r = tg_app.fit_surface_3d(table=t, x_col="X", y_col="Y", z_col="Z", model="plane")
    assert (r["params"]["z0"], r["params"]["a"], r["params"]["b"]) == pytest.approx((2, 3, 0.5))
    assert "'n.d.'" in " ".join(r["warnings"])
    with pytest.raises(tg.ToriGraphError, match="'names'"):
        tg_app.fit_surface_3d(table=t, x_col="X", y_col="Y", z_col="names", model="plane")


# ---- FFT of a table (R11-mistakes-3) -------------------------------------------------------------


def _peak(app, result):
    data = app.table(result["table"]).get_data_dict()
    cols = list(data)
    freq, amp = data[cols[0]], data[cols[3]]
    half = len(freq) // 2
    return freq[max(range(1, half), key=lambda i: amp[i])]


def test_table_fft_takes_the_x_column(tg_app):
    n = 256
    ts = [0.01 * i for i in range(n)]
    s = [math.sin(2 * math.pi * 12.5 * v) for v in ts]
    s2 = [math.sin(2 * math.pi * 25.0 * v) for v in ts]
    t = tg_app.create_table(data={"idx": [float(i) for i in range(n)], "t": ts, "s": s, "s2": s2,
                                  "tt": [repr(v) for v in ts[:-1]] + ["?"], "names": [f"s{i}" for i in range(n)]})
    assert _peak(tg_app, tg_app.fft(table=t, x_col="t", y_col="s")) == pytest.approx(12.5)
    assert _peak(tg_app, tg_app.fft(table=t, x_col="tt", y_col="s")) == pytest.approx(12.5, rel=0.02)
    assert _peak(tg_app, tg_app.fft(table=t, x_col="t", real_col="s", sampling=0.02)) == pytest.approx(6.25)
    assert _peak(tg_app, tg_app.fft(table=t, x_col="t", curve="s2")) == pytest.approx(25.0)
    assert _peak(tg_app, tg_app.fft(table=t, y_col="s")) == pytest.approx(0.125)
    for bad in ({"x_col": "nope", "y_col": "s"}, {"x_col": "names", "y_col": "s"}, {"x_col": "t", "curve": "nope"},
                {"x_col": "t", "y_col": "s", "curve": "s2"}):
        with pytest.raises(tg.ToriGraphError):
            tg_app.fft(table=t, **bad)


# ---- options of the fits (R11-mistakes-4, -5) ----------------------------------------------------


@pytest.fixture
def noisy_table(tg_app):
    x = [0.5 * i for i in range(40)]
    y = [2 * v + 1 + math.sin(7.3 * i) for i, v in enumerate(x)]
    return tg_app.create_table(data={"x": x, "y": y, "e": [0.1 + 0.05 * (i % 7) for i in range(40)]})


def _fits(app):
    line = dict(formula="a*x+b", param_names=["a", "b"])
    return [app.fit_linear, lambda **k: app.fit_polynomial(1, **k), lambda **k: app.fit_nonlinear(**line, **k)]


def test_conf_level_outside_0_1_is_refused(tg_app, noisy_table):
    a = dict(table=noisy_table, x_col="x", y_col="y")
    before = _graphs(tg_app)
    for fit in _fits(tg_app):
        for level in (99, 1.0, 0, -5):
            for band in ("conf_band", "pred_band"):
                with pytest.raises(tg.ToriGraphError, match="conf_level.*0.99"):
                    fit(conf_level=level, **{band: True}, **a)
    assert _graphs(tg_app) == before
    assert tg_app.fit_linear(conf_level=0.99, conf_band=True, **a)["ok"]


def test_weight_col_without_weighting_is_refused(tg_app, noisy_table):
    a = dict(table=noisy_table, x_col="x", y_col="y")
    before = _graphs(tg_app)
    for fit in _fits(tg_app):
        for col in ("e", "nope", 2):
            with pytest.raises(tg.ToriGraphError, match="weighting.*instrumental"):
                fit(weight_col=col, **a)
    assert _graphs(tg_app) == before
    assert tg_app.fit_linear(weight_col="e", weighting="instrumental", **a)["weighting"] == "instrumental"
    assert tg_app.fit_linear(weight_col=None, **a)["weighting"] == "none"


def test_ref_x_without_mode_is_refused(tg_app, noisy_table):
    a = dict(table=noisy_table, x_col="x", y_col="y")
    with pytest.raises(tg.ToriGraphError, match="mode"):
        tg_app.normalize_curve(ref_x=5.0, **a)
    assert tg_app.normalize_curve(ref_x=5.0, mode="ref_x", **a)["ok"]


def test_size_options_out_of_range_are_refused(tg_app):
    xs = [20 + 0.05 * i for i in range(1000)]
    peaks = [10 + 1000 * math.exp(-(((x - 38.4) / 0.15) ** 2)) + 500 * math.exp(-(((x - 44.7) / 0.15) ** 2)) for x in xs]
    a = dict(table=tg_app.create_table(data={"tt": xs, "I": peaks}), x_col="tt", y_col="I")
    for bad in ({"scherrer_k": 0}, {"scherrer_k": 5}, {"instr_fwhm": -1}):
        with pytest.raises(tg.ToriGraphError, match=next(iter(bad))):
            tg_app.analyze_xrd(**bad, **a)
    assert tg_app.analyze_xrd(scherrer_k=0.94, instr_fwhm=0, **a)["ok"]
    for sigma in (0, -1):
        with pytest.raises(tg.ToriGraphError, match="sigma"):
            tg_app.smooth(method="gaussian", sigma=sigma, **a)


def test_fill_and_legend_background_colors(tg_app, noisy_table, tmp_path):
    """Unknown colors were accepted without a word; the legend background was never set."""

    def saved():
        path = tmp_path / "colors.sciprj"
        tg_app.save_project(str(path))
        return path.read_text(encoding="utf-8", errors="replace")

    g = tg_app.plot_xy(noisy_table, "x", "y")
    with pytest.raises(tg.ToriGraphError, match="bluee"):
        g.set_curve_style(0, fill_color="bluee")
    with pytest.raises(tg.ToriGraphError, match="bluee"):
        g.set_legend(background_color="bluee")
    assert "12ab56" not in saved() and "cd34ab" not in saved()
    g.set_legend(background_color="#12ab56", background_alpha=0.5)
    assert "12ab56" in saved()
    g.set_curve_style(0, fill_color="#cd34ab")
    assert "cd34ab" in saved()


# ---- gadgets (R11-mistakes-7) --------------------------------------------------------------------


@pytest.mark.parametrize("kind", ["roi_stats", "delta_cursor"])
def test_gadget_with_unknown_curve_is_refused(tg_app, noisy_table, kind):
    g = tg_app.plot_xy(noisy_table, "x", ["y", "e"])
    for curve in ("nope", 9999, -3):
        with pytest.raises(tg.ToriGraphError, match="(?i)curve"):
            g.attach_gadget(kind, curve=curve)
    assert g.attach_gadget(kind, curve="e")["ok"]
    assert g.attach_gadget(kind, curve=None)["ok"]


# ---- unit of a temperature column (R11-regr10-1) -------------------------------------------------

RATES = [2.0, 5.0, 10.0, 20.0]
TP = [359.99, 369.55, 377.11, 384.98]  # Kissinger, Ea = 100 kJ/mol


@pytest.mark.parametrize("name, kelvin", [
    ("Tp (K)", True), ("Tp / K", True), ("Tp/K", True), ("Tp [K]", True), ("Tp (kelvin)", True), ("Tp（K）", True),
    ("Tp (°C)", False), ("Tp (C)", False), ("Tp [C]", False), ("Tp / C", False), ("Tp (degC)", False)])
def test_unit_in_the_name_of_a_temperature_column(tg_app, name, kelvin):
    temps = TP if kelvin else [v - 273.15 for v in TP]
    t = tg_app.create_table(data={"rate": RATES, name: temps})
    r = tg_app.analyze_kissinger(t, "rate", name)
    assert r["temp_in_celsius"] is not kelvin
    assert r["ea_kj_mol"] == pytest.approx(100.0, abs=0.1)
    assert "warnings" not in r
    k = [1e9 * math.exp(-50000 / 8.314462618 / v) for v in TP]
    t = tg_app.create_table(data={name: temps, "k": k})
    r = tg_app.arrhenius(t, name, "k")
    assert r["temp_in_celsius"] is not kelvin and r["ea_kj_mol"] == pytest.approx(50.0, abs=0.01)


@pytest.mark.parametrize("name", ["Tp", "Tp_K", "T C", "1/K"])
def test_assumed_temperature_unit_is_told(tg_app, name):
    t = tg_app.create_table(data={"rate": RATES, name: TP})
    r = tg_app.analyze_kissinger(t, "rate", name)
    assert r["temp_in_celsius"] is True and "temp_in_celsius" in " ".join(r["warnings"])
    assert "warnings" not in tg_app.analyze_kissinger(t, "rate", name, temp_in_celsius=False)

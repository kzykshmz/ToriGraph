"""Regression tests for reviewed defects in the statistics methods, and one table-driven scale test.

``test_scaled_data_gives_scaled_results`` runs every statistics method and plot on the same data in
other units (x 1e-30 ... x 1e12, X and Y apart).  Add new methods to ``CASES``.
"""

from __future__ import annotations

import math
import random
import re

import pytest

pytestmark = pytest.mark.app


def _table(app, name=None, **cols):
    return app.create_table(name=name, data=cols).name


# --------------------------------------------------------------------------------------------------
# Scale test: numbers, report tables and axis ranges follow the unit of the data exactly
# --------------------------------------------------------------------------------------------------


def _samples():
    rng = random.Random(11)
    n = 24
    a = [round(rng.gauss(50, 6), 2) for _ in range(n)]
    b = [round(1.06 * v + rng.gauss(1.5, 2), 2) for v in a]
    c = [round(rng.gauss(58, 9), 2) for _ in range(n)]
    return {
        "A": a,
        "B": b,
        "C": c,
        "D": a[:-1] + [120.0],
        "T": [round(rng.expovariate(0.1), 1) + 0.1 for _ in range(n)],
        "E": [float(rng.random() < 0.7) for _ in range(n)],
        "G": [float(1 + i % 3) for i in range(n)],
        "H": [float(1 + i // 12) for i in range(n)],
    }


DATA = _samples()
SURFACE = [
    [
        5 + 40 * math.exp(-0.5 * (((c - 9) / 3.0) ** 2 + ((r - 6) / 2.0) ** 2)) + 0.01 * math.sin(7 * r + 3 * c)
        for c in range(20)
    ]
    for r in range(16)
]


def _scaled(app, kx, ky, x_cols, y_cols):
    """Table T with the columns of DATA; x_cols times kx, y_cols times ky, the others as they are."""
    k = {**dict.fromkeys(x_cols, kx), **dict.fromkeys(y_cols, ky)}
    return _table(app, "T", **{c: [v * k.get(c, 1.0) for v in vals] for c, vals in DATA.items()})


def _on_y(cols, call):
    return lambda app, kx, ky: call(app, _scaled(app, kx, ky, (), cols))


def _brackets(call):
    """Significance brackets on a graph whose groups stand at X = 1, 2, 3 times kx."""

    def run(app, kx, ky):
        t = _scaled(app, kx, ky, (), "ABC")
        cols = {}
        for i, c in enumerate("ABC"):
            cols[f"X{c}"] = [(i + 1) * kx] * len(DATA[c])
            cols[c] = [v * ky for v in DATA[c]]
        app.create_table(name="P", data=cols)
        g = app.plot_xy("P", "XA", ["A"], style="scatter")
        for c in "BC":
            g.add_curve("P", c, f"X{c}", style="scatter")
        g.set_axis("x", min=0.4 * kx, max=3.6 * kx)
        g.set_axis("y", min=0.0, max=100 * ky)
        res = dict(call(app, t, g.name))
        res["graph"] = g.name
        return res

    return run


def _matrix(app, kx, ky, kz=1.0):
    return app.create_matrix(
        [[v * kz for v in row] for row in SURFACE], name="M", x_min=0, x_max=19 * kx, y_min=0, y_max=15 * ky
    )


def _histogram(**kw):
    def run(app, t):
        return {"graph": app.plot_histogram(t, "A", **kw).name}

    return run


def _first_rows(app, t, n):
    """The first n rows of column H, where all values are equal."""
    return _table(app, "P", H=app.table(t).get_data_dict()["H"][:n])


def _ellipse(app, kx, ky):
    g = app.plot_xy(_scaled(app, kx, ky, "A", "B"), "A", ["B"], style="scatter")
    g.set_axis("x", min=0.0, max=100 * kx)
    g.set_axis("y", min=0.0, max=100 * ky)
    return {**app.confidence_ellipse(g.name), "graph": g.name}


def _qq(app, t):
    return {"graph": app.plot_qq(t, "A").name}


CASES = {
    "normality": _on_y("A", lambda app, t: app.normality(t, "A")),
    "grubbs": _on_y("D", lambda app, t: app.outlier(t, "D", method="grubbs")),
    "gesd": _on_y("D", lambda app, t: app.outlier(t, "D", method="gesd")),
    "dixon": _on_y("D", lambda app, t: app.outlier(t, "D", method="dixon")),
    **{
        f"anova_{p}": _on_y("ABC", lambda app, t, p=p: app.anova_oneway(t, ["A", "B", "C"], posthoc=p))
        for p in ("holm", "tukey", "games_howell", "dunnett")
    },
    "anova_twoway": _on_y("A", lambda app, t: app.anova_twoway(t, "G", "H", "A")),
    **{
        f"nonparametric_{m}": _on_y("ABC", lambda app, t, m=m, c=c: app.nonparametric(t, c, method=m))
        for m, c in (
            ("auto", ["A", "B"]),
            ("mann_whitney", ["A", "C"]),
            ("wilcoxon", ["A", "B"]),
            ("kruskal", ["A", "B", "C"]),
            ("friedman", ["A", "B", "C"]),
        )
    },
    "brackets_anova": _brackets(lambda app, t, g: app.anova_oneway(t, ["A", "B", "C"], graph=g)),
    "brackets_kruskal": _brackets(lambda app, t, g: app.nonparametric(t, ["A", "B", "C"], method="kruskal", graph=g)),
    "paired_t": _on_y("AB", lambda app, t: app.paired_plot(t, "A", "B")),
    "paired_wilcoxon": _on_y("AB", lambda app, t: app.paired_plot(t, "A", "B", wilcoxon=True)),
    "bland_altman": _on_y("AB", lambda app, t: app.bland_altman(t, "A", "B")),
    "passing_bablok": _on_y("AB", lambda app, t: app.passing_bablok(t, "A", "B")),
    "weibull": _on_y("A", lambda app, t: app.weibull(t, "A")),
    "weibull_censored_mle": _on_y("A", lambda app, t: app.weibull(t, "A", censor_col="E", mle=True)),
    "weibull_three_param": _on_y("A", lambda app, t: app.weibull(t, "A", three_param=True)),
    "probability_gumbel": _on_y("A", lambda app, t: app.probability_plot(t, "A", distribution="gumbel")),
    "probability_lognormal": _on_y("A", lambda app, t: app.probability_plot(t, "A")),
    "kaplan_meier": _on_y("T", lambda app, t: app.kaplan_meier(t, "T", "E")),
    "kaplan_meier_groups": _on_y("T", lambda app, t: app.kaplan_meier(t, "T", "E", group_col="G")),
    "roc": _on_y("A", lambda app, t: app.roc(t, "E", ["A"])),
    "pca": lambda app, kx, ky: app.pca(_scaled(app, kx, ky, "A", "BC"), ["A", "B", "C"]),
    "pca_covariance": _on_y("ABC", lambda app, t: app.pca(t, ["A", "B", "C"], standardize=False)),
    "correlation": lambda app, kx, ky: app.correlation(_scaled(app, kx, ky, "A", "BC"), ["A", "B", "C"]),
    **{
        f"clustering_{m}": lambda app, kx, ky, m=m: app.clustering(
            _scaled(app, kx, ky, "A", "C"), ["A", "C"], method=m, k=3
        )
        for m in ("kmeans", "hierarchical")
    },
    "confidence_ellipse": _ellipse,
    "histogram_pdf": _on_y("A", _histogram(overlay_pdf="normal")),
    "histogram_lognormal": _on_y("A", _histogram(overlay_pdf="lognormal")),
    "histogram_constant": _on_y("H", lambda app, t: {"graph": app.plot_histogram(_first_rows(app, t, 12), "H").name}),
    "histogram_cumulative": _on_y("A", lambda app, t: {"graph": app.plot_histogram_cumulative(t, "A").name}),
    "qq": _on_y("A", _qq),
    **{
        f"surface_{m}": lambda app, kx, ky, m=m: app.fit_surface_3d(matrix=_matrix(app, kx, 1.0, ky).name, model=m)
        for m in ("plane", "paraboloid", "gaussian2d", "lorentzian2d")
    },
    "surface_custom": lambda app, kx, ky: app.fit_surface_3d(
        matrix=_matrix(app, kx, 1.0, ky).name,
        model="custom",
        formula="z0+A*exp(-0.5*(((x-xc)/sx)^2+((y-yc)/sy)^2))",
    ),
    "surface_peaks": lambda app, kx, ky: _matrix(app, kx, 1.0, ky).analyze_2d_peaks(max_peaks=2),
}


def _numbers(app, res):
    """Every number of a reply, of its report tables and of the axis ranges of its graph."""
    out = {}

    def walk(key, v):
        if isinstance(v, bool) or v is None:
            out[key] = v
        elif isinstance(v, (int, float)):
            out[key] = float(v)
        elif isinstance(v, dict):
            for k, w in v.items():
                walk(f"{key}.{k}", w)
        elif isinstance(v, (list, tuple)):
            for i, w in enumerate(v):
                walk(f"{key}[{i}]", w)

    walk("", {k: v for k, v in res.items() if k != "report"})
    for w in app.list_windows():
        if w["type"] == "Table" and w["name"] not in ("T", "P"):
            walk("table", list(app.table(w["name"]).get_data_dict().values()))
        elif w["type"] == "MultiLayer":
            for i, layer in enumerate(app.graph(w["name"]).info()["layers"]):
                walk(f"axes{i}", {a: [d["min"], d["max"]] for a, d in layer["axes"].items()})
                keys = ("type", "x_min", "x_max", "y_min", "y_max")
                walk(f"curves{i}", [{k: c.get(k) for k in keys} for c in layer["curves"]])
    return out


# Not a function of the unit alone: the cutoff of the (0, 0) point of a ROC curve is "above the
# largest value" (max + 1), the number of ticks and the room for the brackets depend on the width of
# the tick labels, the angle of an ellipse and the points along it depend on the ratio X:Y.
SKIP = {
    "brackets_anova": r"axes0\.(y|right)\[1\]",
    "brackets_kruskal": r"axes0\.(y|right)\[1\]",
    "histogram_constant": r"axes0\.(y|right)\[1\]",
    "roc": r"table\[3\]\[0\]",
    "confidence_ellipse": r"table|semi|angle",
    "surface_gaussian2d": r"theta|table\[\d\]\[6\]",
    "surface_lorentzian2d": r"theta|table\[\d\]\[6\]",
}
# The rotated models are not the same family after scaling X alone, and an ellipse is drawn with 120
# points: small differences are right there. The iterative fits stop within their own tolerance.
TOLERANCE = {
    "confidence_ellipse": 2e-3,
    "surface_gaussian2d": 5e-3,
    "surface_lorentzian2d": 2e-2,
    "surface_custom": 1e-4,
    "surface_peaks": 1e-3,
}


def _run_case(app, name, kx, ky):
    app.new_project(force=True)
    skip = re.compile(SKIP.get(name, "$^"))
    return {k: v for k, v in _numbers(app, CASES[name](app, kx, ky)).items() if not skip.search(k)}


def _rules(base, up, tol):
    """How each number follows the unit k: value * k^p, or value + c * log10(k) for logarithms."""
    rules = {}
    for key, v in base.items():
        w = up.get(key)
        rules[key] = (0, 0.0)
        if isinstance(v, float) and isinstance(w, float) and abs(v) > 1e-9:
            p = math.log10(w / v) if w / v > 0 else 0.5
            rules[key] = (round(p), 0.0) if abs(p - round(p)) < tol else (0, w - v)
    return rules


SCALES = (1e-30, 1e-16, 1e-9, 1e-6, 1e6, 1e12)


@pytest.mark.parametrize("name", CASES)
def test_scaled_data_gives_scaled_results(tg_app, name):
    tol = TOLERANCE.get(name, 2e-6)
    base = _run_case(tg_app, name, 1.0, 1.0)
    rules = {
        "x": _rules(base, _run_case(tg_app, name, 10.0, 1.0), tol),
        "y": _rules(base, _run_case(tg_app, name, 1.0, 10.0), tol),
    }
    assert len(base) > 1
    bad = []
    for axis, k in [(axis, k) for axis in "xy" for k in SCALES]:
        if axis == "x" and not any(any(r) for r in rules["x"].values()):
            continue  # the case has no X data
        got = _run_case(tg_app, name, *((k, 1.0) if axis == "x" else (1.0, k)))
        assert got.keys() == base.keys(), (axis, k)
        for key, v in base.items():
            p, c = rules[axis][key]
            want = v * k**p + c * math.log10(k) if isinstance(v, float) else v
            ok = got[key] == want
            if not ok and isinstance(want, float) and isinstance(got[key], float):
                ok = got[key] == pytest.approx(want, rel=tol, abs=1e-9 * k**p)
            if not ok:
                bad.append((axis, k, key, got[key], want))
    assert not bad, bad[:12]


# --------------------------------------------------------------------------------------------------
# Two-way ANOVA with empty cells
# --------------------------------------------------------------------------------------------------

EMPTY_2X3 = [
    (1, 1, 10), (1, 1, 12), (1, 2, 20), (1, 2, 22), (1, 3, 30), (1, 3, 32),
    (2, 1, 11), (2, 1, 13), (2, 2, 25), (2, 2, 27),
]  # fmt: skip


def _anova(app, rows):
    a, b, y = ([float(v) for v in col] for col in zip(*rows))
    res = app.anova_twoway(_table(app, A=a, B=b, Y=y), "A", "B", "Y", plot=False)
    cols = list(app.table(res["table"]).get_data_dict().values())
    rows_ = ("A", "B", "AB", "error", "total")
    return {r: dict(zip(("ss", "df", "ms", "f", "p"), (c[i] for c in cols[1:6]))) for i, r in enumerate(rows_)}, res


@pytest.mark.parametrize("seed", [None, 0, 1, 2, 3])
def test_anova_twoway_empty_cell_does_not_depend_on_row_order(tg_app, seed):
    rows = list(EMPTY_2X3)
    if seed is not None:
        random.Random(seed).shuffle(rows)
    rep, res = _anova(tg_app, rows)
    # five cells, each with two values 2 apart
    assert rep["error"]["ss"] == pytest.approx(10.0, rel=1e-9)
    assert rep["error"]["df"] == 5
    # a factor of 3 levels has 2 degrees of freedom; Type II SS by hand from the additive model
    assert (rep["A"]["df"], rep["B"]["df"], rep["AB"]["df"]) == (1, 2, 1)
    assert rep["A"]["ss"] == pytest.approx(18.0, rel=1e-9)
    assert rep["AB"]["ss"] == pytest.approx(8.0, rel=1e-9)
    assert rep["AB"]["f"] == pytest.approx(4.0, rel=1e-9)
    assert res["f_factor_b"] == pytest.approx(rep["B"]["ss"] / 2 / 2.0, rel=1e-9)


def test_anova_twoway_without_interaction_contrast(tg_app):
    """A 2 x 2 design with one empty cell has nothing to test the interaction with."""
    rep, res = _anova(tg_app, [(1, 1, 10), (1, 1, 12), (1, 2, 20), (1, 2, 22), (2, 1, 15), (2, 1, 17)])
    assert rep["AB"]["df"] == 0
    assert res["f_interaction"] is None and res["p_interaction"] is None
    assert rep["A"]["f"] == pytest.approx(12.5) and rep["B"]["f"] == pytest.approx(50.0)
    assert rep["error"]["ss"] == pytest.approx(6.0)


# --------------------------------------------------------------------------------------------------
# Passing-Bablok
# --------------------------------------------------------------------------------------------------


def test_passing_bablok_decimals_equal_integers(tg_app):
    """Pairs with slope -1 are left out also when the data have a decimal (123, 131 or 12.3, 13.1)."""
    rng = random.Random(4)
    bad = []
    for _ in range(25):
        a = [float(rng.randint(100, 300)) for _ in range(rng.randint(12, 40))]
        b = [float(round(1.03 * v + rng.gauss(0, 12))) for v in a]
        t = _table(tg_app, A=a, B=b, C=[v / 10 for v in a], D=[v / 10 for v in b])
        r1 = tg_app.passing_bablok(t, "A", "B", plot=False)
        r2 = tg_app.passing_bablok(t, "C", "D", plot=False)
        for key in ("slope", "slope_ci_low", "slope_ci_high"):
            if r2[key] != pytest.approx(r1[key], rel=1e-9):
                bad.append((len(a), key, r2[key], r1[key]))
    assert not bad


def test_passing_bablok_refuses_too_many_rows(tg_app):
    """All pairs are stored: 100,000 rows took 38 GB; the limit is named in the message."""
    n = 10001
    t = _table(tg_app, A=[float(i) for i in range(n)], B=[1.1 * i for i in range(n)])
    with pytest.raises(Exception, match=r"at most 10000 rows \(10001 found\)"):
        tg_app.passing_bablok(t, "A", "B", plot=False)


# --------------------------------------------------------------------------------------------------
# Normality
# --------------------------------------------------------------------------------------------------


def _t30(seed, n=20000):
    rng = random.Random(seed)
    return [rng.gauss(0, 1) / math.sqrt(rng.gammavariate(15, 2) / 30) for _ in range(n)]


def test_normality_of_a_large_sample_uses_all_values(tg_app):
    """Shapiro-Wilk came from 5000 evenly spaced quantiles: these data were called normal."""
    res = tg_app.normality(_table(tg_app, A=_t30(1)), "A")
    assert res["shapiro_wilk_w"] == pytest.approx(0.9995215, abs=2e-6)  # scipy.stats.shapiro
    assert res["shapiro_wilk_p"] < 0.001  # 3.8e-5
    assert res["anderson_darling_p"] < 0.05 and res["is_normal"] is False
    assert "approximate" in res["notice"]
    assert "N > 5000" in str(list(tg_app.table(res["table"]).get_data_dict().values())[0][1])


def test_normality_sheet_has_only_p_values_in_the_p_column(tg_app):
    """The first row had the SD under p_value and the mean under Statistic."""
    rng = random.Random(3)
    vals = [rng.gauss(1.2e-11, 5.6e-12) for _ in range(20)]
    res = tg_app.normality(_table(tg_app, A=vals), "A")
    test, stat, p, decision = list(tg_app.table(res["table"]).get_data_dict().values())[:4]
    assert "N=20" in test[0] and f"{res['mean']:.6g}" in test[0] and f"{res['sd']:.5g}" in test[0]
    assert (stat[0], p[0]) == (None, None) and not decision[0]
    assert stat[1] == pytest.approx(res["shapiro_wilk_w"]) and p[1] == pytest.approx(res["shapiro_wilk_p"])
    assert "notice" not in res


def test_normality_of_equal_values_has_no_statistics(tg_app):
    res = tg_app.normality(_table(tg_app, A=[5.1] * 8), "A")
    for key in ("shapiro_wilk_w", "shapiro_wilk_p", "ks_d", "ks_p", "anderson_darling_a2", "anderson_darling_p"):
        assert res[key] is None, key
    assert res["is_normal"] is False and "equal" in res["notice"]


# --------------------------------------------------------------------------------------------------
# Groups without variation: no invented t = 1e6 or F = 1e12
# --------------------------------------------------------------------------------------------------


@pytest.mark.parametrize("posthoc", ["holm", "tukey", "games_howell", "dunnett"])
def test_anova_of_constant_groups_has_no_invented_numbers(tg_app, posthoc):
    t = _table(tg_app, c1=[5.0] * 6, c2=[5.1] * 6, c3=[5.2] * 6)
    res = tg_app.anova_oneway(t, ["c1", "c2", "c3"], posthoc=posthoc)
    assert (res["f_statistic"], res["p_value"]) == (None, 0.0)
    assert "no variation" in res["notice"]
    rows = res["report"]["data"]
    assert len(res["comparisons"]) == (2 if posthoc == "dunnett" else 3)
    for c, row in zip(res["comparisons"], rows[1:]):
        assert (c["statistic"], c["p_raw"], c["p_adj"]) == (None, 0.0, 0.0)
        assert row["Statistic"] is None and row["p_adj"] == 0.0
    assert rows[0]["Statistic"] is None and rows[0]["p_value"] == 0.0
    assert rows[-1]["Statistic"] is None and rows[-1]["p_value"] is None  # the note


@pytest.mark.parametrize("posthoc", ["holm", "tukey", "games_howell", "dunnett"])
def test_anova_reply_is_the_report_sheet(tg_app, posthoc):
    """One constant group among three: the reply computed its own numbers without rounding limits."""
    t = _table(tg_app, A=[5.1] * 6, B=[5.0, 5.2, 5.3, 4.9, 5.1, 5.4], C=[6.1, 6.0, 6.3, 6.2, 5.9, 6.1])
    res = tg_app.anova_oneway(t, ["A", "B", "C"], posthoc=posthoc)
    rows = res["report"]["data"]
    assert rows[0]["Statistic"] == pytest.approx(res["f_statistic"], rel=1e-12)
    for c, row in zip(res["comparisons"], rows[1:]):
        assert abs(row["Statistic"]) == pytest.approx(c["statistic"], rel=1e-12)
        assert row["df1" if posthoc == "holm" else "df2"] == pytest.approx(c["df"], rel=1e-12)
        assert (row["p_value"], row["p_adj"]) == pytest.approx((c["p_raw"], c["p_adj"]), rel=1e-12)
        if posthoc == "holm":  # a t test has one number of degrees of freedom
            assert row["df2"] is None


def test_anova_bonferroni_is_not_holm(tg_app):
    """R14-statsig-2: posthoc="bonferroni" gave Holm's p values, 0.0376 for the pair A-C."""
    t = _table(
        tg_app,
        A=[10.4, 10.1, 11.0, 9.5, 10.4, 10.6],
        B=[11.6, 11.3, 10.6, 12.2, 11.4, 11.8],
        C=[10.9, 11.3, 10.3, 11.4, 12.1, 11.4],
    )
    holm = tg_app.anova_oneway(t, ["A", "B", "C"], posthoc="holm")
    res = tg_app.anova_oneway(t, ["A", "B", "C"], posthoc="bonferroni")
    assert res["posthoc"] == "bonferroni"
    raw = [c["p_raw"] for c in holm["comparisons"]]
    assert [c["p_raw"] for c in res["comparisons"]] == raw
    want = [min(1.0, 3 * p) for p in raw]
    assert [c["p_adj"] for c in res["comparisons"]] == pytest.approx(want, rel=1e-12)
    assert [c["significant"] for c in res["comparisons"]] == [True, False, False]
    rows = res["report"]["data"][1:]
    assert [r["p_adj"] for r in rows] == pytest.approx(want, rel=1e-12)
    assert [r["df1"] for r in rows] == pytest.approx([c["df"] for c in res["comparisons"]], rel=1e-12)


def test_anova_of_equal_groups_is_not_significant(tg_app):
    t = _table(tg_app, c1=[5.1] * 4, c2=[5.1] * 4)
    res = tg_app.anova_oneway(t, ["c1", "c2"])
    assert (res["f_statistic"], res["p_value"]) == (0.0, 1.0)
    assert (res["comparisons"][0]["statistic"], res["comparisons"][0]["p_value"]) == (0.0, 1.0)
    assert "notice" not in res


def test_anova_twoway_of_constant_cells(tg_app):
    rows = [(a, b, 5.0 + 0.1 * a + 0.2 * b) for a in (1, 2) for b in (1, 2) for _ in range(3)]
    rep, res = _anova(tg_app, rows)
    assert (res["f_factor_a"], res["p_factor_a"]) == (None, 0.0) and "no variation" in res["notice"]
    assert (rep["A"]["f"], rep["A"]["p"]) == (None, 0.0) and rep["AB"]["p"] == 1.0


# --------------------------------------------------------------------------------------------------
# Paired comparison plot
# --------------------------------------------------------------------------------------------------


def test_paired_plot_draws_the_pairs_as_one_curve(tg_app, tmp_path):
    """An arrow object per pair: 12,500 pairs took over a minute."""
    tg_app.new_project(force=True)
    n = 3000
    rng = random.Random(2)
    a = [rng.gauss(50, 5) for _ in range(n)]
    t = _table(tg_app, "Pairs", A=a, B=[v + rng.gauss(2, 3) for v in a])
    g = tg_app.graph(tg_app.paired_plot(t, "A", "B")["graph"])
    layer = g.info()["layers"][0]
    legend = layer["legend_text"]
    assert len(layer["curves"]) == 5
    assert "Lines" not in str(legend) and "PairY" not in str(legend)
    path = tmp_path / "paired.sciprj"
    tg_app.save_project(str(path))
    assert path.read_text(encoding="utf-8").count("<line>") == 3  # the bracket
    tg_app.open_project(str(path), force=True)
    again = tg_app.graph(g.name).info()["layers"][0]
    assert (len(again["curves"]), again["legend_text"]) == (5, legend)


# --------------------------------------------------------------------------------------------------
# FFT
# --------------------------------------------------------------------------------------------------


@pytest.mark.parametrize("language", ["en", "ja"])
@pytest.mark.parametrize("inverse", [False, True])
def test_fft_axis_title_keeps_its_unit(tg_app, tmp_path, language, inverse):
    """'Frequency (Hz)' became 'Frequency' with the next refresh of the automatic titles."""
    tg_app.set_language(language)
    try:
        tg_app.new_project(force=True)
        ts = [0.01 * i for i in range(128)]
        t = _table(tg_app, "Wave", t=ts, y=[math.sin(2 * math.pi * 5 * v) for v in ts])
        src = tg_app.plot_xy(t, "t", ["y"], style="line")
        tg_app.call("signal.fft", graph=src.name, curve=0, inverse=inverse)
        g = [w["name"] for w in tg_app.list_windows() if w["type"] == "MultiLayer"][-1]
        assert g != src.name

        def title():
            return tg_app.graph(g).info()["layers"][0]["axes"]["x"]["title"]

        first = title()
        assert first.endswith("(s)" if inverse else "(Hz)")
        tg_app.table(t).set_meta("y", long_name="Signal")
        assert title() == first
        path = tmp_path / "fft.sciprj"
        tg_app.save_project(str(path))
        tg_app.open_project(str(path), force=True)
        assert title() == first
    finally:
        tg_app.set_language("ja")


# --------------------------------------------------------------------------------------------------
# Weibull
# --------------------------------------------------------------------------------------------------


@pytest.mark.parametrize("mle", [False, True])
def test_weibull_box_says_which_error_it_shows(tg_app, tmp_path, mle):
    """The error of the regression line is several times smaller than the sampling error of m."""
    tg_app.new_project(force=True)
    rng = random.Random(8)
    t = _table(tg_app, S=[300 * rng.weibullvariate(1, 10) for _ in range(20)])
    res = tg_app.weibull(t, "S", mle=mle)
    assert res["beta_se"] < res["mle_beta_se"] or mle
    path = tmp_path / "weibull.sciprj"
    tg_app.save_project(str(path))
    text = path.read_text(encoding="utf-8")
    said = any(
        w in text
        for w in ("error of the regression line only", "\u56de\u5e30\u76f4\u7dda\u306e\u8aa4\u5dee\u306e\u307f")
    )
    assert said is not mle


# --------------------------------------------------------------------------------------------------
# Text columns
# --------------------------------------------------------------------------------------------------

TEXT_GAPS = {3: "n/a", 10: "", 17: "-"}
TEXT_CASES = {
    "normality": lambda app: app.normality("T", "C"),
    "outlier": lambda app: app.outlier("T", "C"),
    "anova": lambda app: app.anova_oneway("T", ["A", "B", "C"]),
    "anova_dunnett": lambda app: app.anova_oneway("T", ["A", "B", "C"], posthoc="dunnett", control="C"),
    "anova_twoway": lambda app: app.anova_twoway("T", "G", "H", "C"),
    "kruskal": lambda app: app.nonparametric("T", ["A", "B", "C"], test="kruskal_wallis"),
    "wilcoxon": lambda app: app.nonparametric("T", ["A", "C"], test="wilcoxon"),
    "paired": lambda app: app.paired_plot("T", "A", "C"),
    "bland_altman": lambda app: app.bland_altman("T", "A", "C"),
    "passing_bablok": lambda app: app.passing_bablok("T", "A", "C"),
    "weibull": lambda app: app.weibull("T", "C"),
    "weibull_censored": lambda app: app.weibull("T", "C", censor_col="E", mle=True),
    "kaplan_meier": lambda app: app.kaplan_meier("T", "C", "E", group_col="H"),
    "roc": lambda app: app.roc("T", "E", ["C"]),
    "roc_two": lambda app: app.roc("T", "E", ["A", "C"]),
    "pca": lambda app: app.pca("T", ["A", "B", "C"]),
    "correlation": lambda app: app.correlation("T", ["A", "B", "C"]),
    "spearman": lambda app: app.correlation("T", ["A", "B", "C"], method="spearman"),
    "kmeans": lambda app: app.clustering("T", ["A", "C"], k=3),
    "hierarchical": lambda app: app.clustering("T", ["A", "C"], k=3, method="hierarchical"),
    "logistic": lambda app: app.fit_logistic("T", "C", "E"),
    "mlr": lambda app: app.fit_mlr("T", ["B", "C"], "A"),
    "box": lambda app: {"graph": app.plot_box("T", ["A", "C"]).name},
    "violin": lambda app: {"graph": app.plot_violin("T", ["C"]).name},
    "histogram": lambda app: {"graph": app.plot_histogram("T", ["C"]).name},
    "histogram_bins": lambda app: {"graph": app.plot_histogram("T", ["G", "C"], bins=10).name},
    "qq": lambda app: {"graph": app.plot_qq("T", "C").name},
    "pareto": lambda app: {"graph": app.plot_pareto("T", "C").name},
    "pie": lambda app: {"graph": app.plot_pie("T", "C").name},
    "ternary": lambda app: {"graph": app.plot_ternary("T", "A", "B", "C").name},
}


@pytest.mark.parametrize("name", TEXT_CASES)
def test_text_column_counts_like_the_same_numbers(tg_app, name):
    """A column of text such as "5,812.30", with words and gaps, is the numeric column with empty cells."""

    def run(text):
        tg_app.new_project(force=True)
        rows = len(DATA["A"])
        cols = {k: [v * 100 for v in DATA[k]] if k in "ABC" else DATA[k] for k in "ABCEGH"}
        tg_app.call("table.create", name="T", rows=rows, cols=len(cols), columns=list(cols))
        for k, vals in cols.items():
            tg_app.call("table.set_column_data", table="T", col=k, data=vals, mode="numeric")
        gaps = [None if r in TEXT_GAPS else round(v, 2) for r, v in enumerate(cols["C"])]
        words = [TEXT_GAPS[r] if v is None else f"{v:,.2f}" for r, v in enumerate(gaps)]
        data, mode = (words, "text") if text else (gaps, "numeric")
        tg_app.call("table.set_column_data", table="T", col="C", data=data, mode=mode)
        return _numbers(tg_app, TEXT_CASES[name](tg_app))

    want, got = run(False), run(True)
    assert len(want) > 1
    same = {k: v if v is None else pytest.approx(v, rel=1e-9, abs=1e-9) for k, v in want.items()}
    bad = [(k, got.get(k), v) for k, v in want.items() if got.get(k) != same[k]]
    assert got.keys() == want.keys() and not bad, bad[:12]


def test_groups_without_a_value_are_named(tg_app):
    """A group that cannot enter the test is named in the reply instead of vanishing."""
    t = _table(tg_app, A=[5.1, 4.9, 5.3, 5.0], B=[5.6, 5.8, 5.5, 5.9], Empty=[None] * 4, Words=["x", "y", "z", "n/a"])
    cols = ["A", "Empty", "B", "Words"]
    res = tg_app.anova_oneway(t, cols)
    assert res["df_between"] == 1 and "Empty, Words" in res["notice"]
    res = tg_app.nonparametric(t, cols, test="kruskal_wallis")
    assert res["ok"] and "Empty, Words" in res["notice"]
    assert "notice" not in tg_app.anova_oneway(t, ["A", "B"])
    assert "notice" not in tg_app.nonparametric(t, ["A", "B"], test="mann_whitney")
    third = _table(tg_app, "Third", A=[1.0, 2.0, 3.0], B=[2.0, 3.0, 5.0], C=[9.0, 8.0, 7.0])
    for test in ("mann_whitney", "wilcoxon"):
        res = tg_app.nonparametric(third, ["A", "B", "C"], test=test)
        assert "not used: C" in res["notice"], test


def test_kaplan_meier_of_one_group_has_no_log_rank_p(tg_app):
    t = _table(tg_app, T=[1.0, 2.0, 3.0, 4.0, 5.0, 6.0], E=[1, 0, 1, 1, 0, 1], G=[1, 1, 1, 2, 2, 2], One=[1] * 6)
    assert tg_app.kaplan_meier(t, "T", "E")["log_rank_p"] is None
    assert tg_app.kaplan_meier(t, "T", "E", group_col="One")["log_rank_p"] is None
    assert 0.0 < tg_app.kaplan_meier(t, "T", "E", group_col="G")["log_rank_p"] < 1.0


# --------------------------------------------------------------------------------------------------
# xlim and ylim of the plot methods (python/API.md, "Axis ranges")
# --------------------------------------------------------------------------------------------------

LIM_CASES = {
    "xy": lambda app, t, **k: app.plot_xy(t, "X", ["a", "b"], **k),
    "stacked_bars": lambda app, t, **k: app.plot_stacked_bars(t, "X", ["a", "b"], **k),
    "double_y": lambda app, t, **k: app.plot_double_y(t, "X", "a", "b", **k),
    "waterfall": lambda app, t, **k: app.plot_waterfall(t, "X", ["a", "b"], **k),
    "waterfall_xrd": lambda app, t, **k: app.plot_waterfall(t, "X", ["p", "q", "r"], y_offset_pct=30, **k),
    "histogram": lambda app, t, **k: app.plot_histogram(t, ["a"], **k),
    "box": lambda app, t, **k: app.plot_box(t, ["a", "b"], **k),
    "violin": lambda app, t, **k: app.plot_violin(t, ["a", "b"], **k),
    "pareto": lambda app, t, **k: app.plot_pareto(t, "a", **k),
    "qq": lambda app, t, **k: app.plot_qq(t, "a", **k),
    "vectors": lambda app, t, **k: app.plot_vectors(t, ["X", "b", "a", "u"], **k),
    "function": lambda app, t, **k: app.plot_function("x^2", **k),
    "matrix": lambda app, t, **k: app.plot_matrix(app.create_matrix([[i * j for i in range(10)] for j in range(10)]), **k),
}


@pytest.mark.parametrize("xlim, ylim", [((2, 5), (1, 3)), ((4, 16), (0, 60)), ((3, 30), (-5, 900))])
@pytest.mark.parametrize("name", LIM_CASES)
def test_the_range_given_to_a_plot_method_is_the_range_shown(tg_app, name, xlim, ylim):
    tg_app.new_project(force=True)
    x = [float(i) for i in range(1, 21)]
    peaks = {c: [5 + 90 * math.exp(-((v - m) ** 2)) for v in x] for c, m in (("p", 6), ("q", 10), ("r", 14))}
    t = _table(tg_app, X=x, a=[v * v for v in x], b=[v * 3 for v in x], u=[1.0] * 20, **peaks)
    axes = LIM_CASES[name](tg_app, t, xlim=xlim, ylim=ylim).info()["layers"][0]["axes"]
    shown = [(axes[a]["min"], axes[a]["max"]) for a in "xy"]
    assert shown == [pytest.approx(xlim), pytest.approx(ylim)]


def test_kaplan_meier_leaves_out_rows_with_an_unknown_status(tg_app):
    """A word that is not understood was counted as censored without a word."""
    t = [float(i) for i in range(1, 11)]
    g = ["a", "b"] * 5
    words = ["failed"] * 3 + ["foo"] + ["failed"] * 6
    got = tg_app.kaplan_meier(_table(tg_app, T=t, S=words, G=g), "T", "S", group_col="G")
    keep = [i for i in range(10) if i != 3]
    want = tg_app.kaplan_meier(
        _table(tg_app, T=[t[i] for i in keep], S=["failed"] * 9, G=[g[i] for i in keep]), "T", "S", group_col="G"
    )
    assert got["log_rank_p"] == pytest.approx(want["log_rank_p"], rel=1e-9)
    assert "1" in got["notice"] and "notice" not in want


# --------------------------------------------------------------------------------------------------
# Values far from zero: the text shows the digits that the spread of the data makes meaningful
# --------------------------------------------------------------------------------------------------


def _offset_table(app):
    rng = random.Random(5)
    a = [101325.4 + rng.gauss(0, 0.5) for _ in range(20)]
    b = [101326.3 + rng.gauss(0, 0.5) for _ in range(20)]
    return _table(
        app,
        "Off",
        A=a,
        B=b,
        C=[v + 0.4 for v in reversed(a)],
        X=[v - 101320.0 + rng.gauss(0, 0.05) for v in a],
        Low=[rng.gauss(0, 0.2) for _ in range(20)],
        S=[0.0] * 10 + [1.0] * 10,
        P=a[:10] + b[:10],
    )


OFFSET_CASES = {
    "normality": lambda app, t: app.normality(t, "A"),
    "normality_callout": lambda app, t: app.normality(t, "A", graph=app.plot_histogram(t, ["A"]).name),
    "anova": lambda app, t: app.anova_oneway(t, ["A", "B", "C"]),
    "roc": lambda app, t: app.roc(t, "S", ["P"]),
    "bland_altman": lambda app, t: app.bland_altman(t, "A", "Low"),
    "passing_bablok": lambda app, t: app.passing_bablok(t, "X", "A"),
    "weibull": lambda app, t: app.weibull(t, "A"),
    "weibull_mle": lambda app, t: app.weibull(t, "A", mle=True),
    "weibull_three": lambda app, t: app.weibull(t, "A", three_param=True),
    "gumbel": lambda app, t: app.probability_plot(t, "A", distribution="gumbel", return_period=100),
    "lognormal": lambda app, t: app.probability_plot(t, "A", distribution="lognormal"),
}


@pytest.mark.parametrize("name", OFFSET_CASES)
def test_statistics_texts_keep_the_digits_of_data_far_from_zero(tg_app, tmp_path, name):
    """The mean 101325.4 with an SD of 0.5 was written 1.0133e+05: 5 Pa off, ten times the SD."""
    tg_app.new_project(force=True)
    OFFSET_CASES[name](tg_app, _offset_table(tg_app))
    path = tmp_path / "offset.sciprj"
    tg_app.save_project(str(path))
    log = re.search(r"<log>(.*?)</log>", path.read_text(encoding="utf-8"), re.S)
    shown = [log.group(1) if log else ""]
    for w in tg_app.list_windows():
        if w["type"] == "MultiLayer":
            for layer in tg_app.graph(w["name"]).inspect()["layers"]:
                shown += [m["text"] for m in layer.get("text_markers", [])]
        elif w["type"] == "Table" and w["name"] != "Off":
            for cells in tg_app.table(w["name"]).get_data_dict().values():
                shown += [c for c in cells if isinstance(c, str)]
    values = [m for s in shown for m in re.findall(r"\d+(?:\.\d+)?(?:e[+-]\d+)?", s) if 9e4 < float(m) < 1.1e5]
    assert values, shown
    assert not [v for v in values if not re.fullmatch(r"\d{5,6}\.\d+", v)], shown


# --------------------------------------------------------------------------------------------------
# Column names of fit results after a statistics command
# --------------------------------------------------------------------------------------------------


def test_a_statistics_command_does_not_rename_the_columns_of_fit_results(tg_app):
    """In Japanese "Value" was "\u5024" before the first statistics command and "\u6e2c\u5b9a\u5024" after it."""
    tg_app.new_project(force=True)
    tg_app.set_language("ja")
    rng = random.Random(2)
    x = [i / 6 for i in range(60)]
    t = _table(
        tg_app,
        "Decay",
        x=x,
        a=[5 * math.exp(-v / 2) + 1 + rng.gauss(0, 0.02) for v in x],
        b=[3 * math.exp(-v / 2) + 1 + rng.gauss(0, 0.02) for v in x],
    )
    g = tg_app.plot_xy(t, "x", ["a", "b"]).name
    paired = tg_app.paired_plot(t, "a", "b")

    def long_names(table):
        return [c["long_name"] for c in tg_app.table(table).info()["columns"]]

    res = tg_app.fit_global(graph=g, model="ExpDec1", shared_params=["t"])
    names = [c["name"] for c in tg_app.table(res["summary_table"]).info()["columns"]]
    assert "\u5024" in names and "\u6e2c\u5b9a\u5024" not in names, names
    before = {w["name"] for w in tg_app.list_windows()}
    tg_app.fit_piecewise(2, graph=g, curve=0)
    new = [w["name"] for w in tg_app.list_windows() if w["type"] == "Table" and w["name"] not in before]
    assert new and all("\u6e2c\u5b9a\u5024" not in long_names(w) for w in new), [long_names(w) for w in new]
    # the measured values on the axis of the paired plot keep their title
    title = [
        layer["axes"]["y"]["title"]
        for w in tg_app.list_windows()
        if w["type"] == "MultiLayer" and w["name"] != g
        for layer in tg_app.graph(w["name"]).info()["layers"]
    ]
    assert "\u6e2c\u5b9a\u5024" in title, (title, paired)


# --------------------------------------------------------------------------------------------------
# Histograms of several columns
# --------------------------------------------------------------------------------------------------


def _hist(app, name):
    layer = app.graph(name).inspect()["layers"][0]
    return [(c["points"], c["x_min"], c["x_max"], c["y_max"]) for c in layer["curves"]]


def _widths(app, name):
    return [(hi - lo) / (n - 1) for n, lo, hi, _ in _hist(app, name)]


def test_histograms_in_one_graph_share_the_bin_width(tg_app, tmp_path):
    """Bins of 0.5 and of 1 side by side: the second of two equal samples looked twice as frequent."""
    tg_app.new_project(force=True)
    rng = random.Random(1)
    a = [rng.gauss(0, 1) for _ in range(500)]
    b = [rng.gauss(2, 1.3) for _ in range(500)]
    t = _table(tg_app, "Two", A=a, B=b)
    alone = [_widths(tg_app, tg_app.plot_histogram(t, [c]).name)[0] for c in "AB"]
    assert alone[0] != pytest.approx(alone[1])  # the case of this test: the columns alone differ
    g = tg_app.plot_histogram(t, ["A", "B"])
    both = _hist(tg_app, g.name)
    assert _widths(tg_app, g.name) == [pytest.approx(min(alone))] * 2
    path = tmp_path / "two.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path), force=True)
    assert _hist(tg_app, g.name) == [pytest.approx(c) for c in both]
    # new data in one column: still one width
    tg_app.table("Two").set_column("B", [3 * v for v in b])
    widths = _widths(tg_app, g.name)
    assert widths[0] == pytest.approx(widths[1])
    # the histogram that stays alone has its own bins again
    tg_app.graph(g.name).remove_curve(1)
    assert _widths(tg_app, g.name) == [pytest.approx(alone[0])]


# --------------------------------------------------------------------------------------------------
# Tilted names of the groups
# --------------------------------------------------------------------------------------------------

GROUP_NAMES = {
    "short": ["As-received", "T6 120 C 24 h", "T73 over-aged", "H-charged T6", "H-charged T73", "Re-aged"],
    "long": [f"Long group name {i}" for i in range(1, 7)],
}
GROUP_PLOTS = {
    "box": lambda app, names, data: app.plot_box(app.create_table(data=data), names),
    "violin": lambda app, names, data: app.plot_violin(app.create_table(data=data), names),
    "bars": lambda app, names, data: app.plot_bars(app.create_table(data={"m": names, "v": [3.0, 1, 2, 4, 5, 6]})),
    "line": lambda app, names, data: app.plot_xy(app.create_table(data={"m": names, "v": [3.0, 1, 2, 4, 5, 6]})),
}


@pytest.mark.parametrize("names", GROUP_NAMES)
@pytest.mark.parametrize("plot", GROUP_PLOTS)
def test_the_first_tilted_group_name_is_inside_the_page(tg_app, tmp_path, plot, names):
    """"As-received" began outside the page: "s-received" on the screen and in every export."""
    image = pytest.importorskip("PIL.Image")
    tg_app.new_project(force=True)
    rng = random.Random(3)
    data = {n: [rng.gauss(400 + 20 * i, 15) for _ in range(20)] for i, n in enumerate(GROUP_NAMES[names])}
    g = GROUP_PLOTS[plot](tg_app, GROUP_NAMES[names], data)
    for w in g.diagnose_layout():
        if w["code"] == "TICK_LABEL_CLIPPED":  # also reported for the empty corner of a turned label
            assert w["details"]["reason"] == "clipped"
            assert w["details"]["bbox_px"][0] >= w["details"]["clip_px"][0] - 1, w
    path = tmp_path / "groups.png"
    g.export(str(path), dpi=150)
    with image.open(path) as img:
        gray = img.convert("L")
        assert min(gray.crop((0, 0, 2, gray.height)).getdata()) > 200

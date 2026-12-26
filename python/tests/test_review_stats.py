"""Regression tests for reviewed defects in the statistics methods."""

from __future__ import annotations

import random

import pytest

pytestmark = pytest.mark.app


def _table(app, name=None, **cols):
    return app.create_table(name=name, data=cols).name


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

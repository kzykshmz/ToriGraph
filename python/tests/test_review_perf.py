"""Regression tests for the time of commands with results of many cells.

Each time is compared with that of another command on the same data, so that a slow or busy
computer does not matter.
"""

from __future__ import annotations

import math
import random
import statistics
import time

import pytest

pytestmark = pytest.mark.app


@pytest.fixture()
def app(tg_app):
    tg_app.call("app.new_project")
    return tg_app


def _timed(call):
    start = time.perf_counter()
    result = call()
    return time.perf_counter() - start, result


def test_matrix_results_are_as_fast_as_a_formula(app):
    """R6-bigdata-3: one undo command and one update of all windows per cell of the result."""
    n = 500
    app.call("matrix.create", name="PerfM", rows=n, cols=n)
    formula, _ = _timed(lambda: app.call("matrix.set_formula", matrix="PerfM", formula="i+1000*j"))
    app.call("plot.matrix", matrix="PerfM")
    seconds, res = _timed(lambda: app.call("matrix.filter2d", matrix="PerfM", method="median"))
    assert seconds < 1.0 + 5.0 * formula
    source = app.call("matrix.get_data", matrix="PerfM")["data"]
    median = app.call("matrix.get_data", matrix=res["name"])["data"]
    for r, c in ((1, 1), (5, 300), (n - 2, 7), (n - 2, n - 2)):  # the median of a plane is the plane
        assert median[r][c] == source[r][c]


def test_result_sheets_of_a_long_table(app):
    """R6-bigdata-4: the same for the cells of result sheets."""
    rng = random.Random(4)
    n = 15000
    a = [rng.gauss(50, 5) for _ in range(n)]
    b = [v + rng.gauss(0.5, 1) for v in a]
    state = [float(i % 2) for i in range(n)]
    app.create_table(name="PerfT", data={"X": list(range(n)), "A": a, "B": b, "S": state})
    smooth, _ = _timed(  # makes a sheet of the same length and a graph, always in one step
        lambda: app.call("signal.smooth", table="PerfT", x_col="X", y_col="A", window=11)
    )
    calls = [
        ("stats.pca", {"cols": ["A", "B"]}),
        ("stats.roc", {"state_col": "S", "score_col": "A"}),
        ("plot.qq", {"col": "A"}),
        ("stats.bland_altman", {"col_a": "A", "col_b": "B"}),
    ]
    seconds, results = 0.0, []
    for method, params in calls:  # the better of two: other programs may take the processor
        runs = [_timed(lambda m=method, p=params: app.call(m, table="PerfT", **p)) for _ in range(2)]
        seconds += min(t for t, _ in runs)
        results.append(runs[0][1])
    assert seconds < 14.0 * smooth  # 6 times; it was 27 times
    diff = [x - y for x, y in zip(a, b)]
    assert results[-1]["mean_bias"] == pytest.approx(statistics.fmean(diff), abs=1e-9)


def test_correlation_matrix_reads_each_column_once(app):
    """The heat map read the cells of the sheet again for each pair of columns."""
    rng = random.Random(5)
    n, k = 5000, 50
    cols = {f"C{i}": [rng.gauss(0, 1) for _ in range(n)] for i in range(k)}
    cols["C1"] = [v + 0.5 * w for v, w in zip(cols["C0"], cols["C1"])]
    gaps = list(cols["C2"])
    gaps[3] = None  # the pair without row 3
    cols["C2"] = gaps
    create, _ = _timed(lambda: app.create_table(name="PerfCorr", data=cols))
    seconds, res = _timed(lambda: app.call("stats.correlation", table="PerfCorr", cols=list(cols)))
    assert seconds < 3.0 * create  # as long as creating the table; it was 5 times
    m = app.call("matrix.get_data", matrix=res["matrix"])["data"]
    keep = [i for i in range(n) if i != 3]

    def r(x, y):
        return statistics.correlation([cols[x][i] for i in keep], [cols[y][i] for i in keep])

    assert m[0][1] == pytest.approx(statistics.correlation(cols["C0"], cols["C1"]), abs=1e-9)
    assert m[2][0] == pytest.approx(r("C2", "C0"), abs=1e-9)
    assert all(math.isclose(m[i][i], 1.0) for i in range(k))

"""Regression tests for the peak analyzer: start positions, integration, baseline curve, labels."""

from __future__ import annotations

import math
import random
from typing import Any, List, Sequence, Tuple

import pytest

import torigraph as tg

pytestmark = pytest.mark.app

LN2 = math.log(2)


def _gauss(x: float, height: float, center: float, fwhm: float) -> float:
    return height * math.exp(-4 * LN2 * ((x - center) / fwhm) ** 2)


def _lorentz(x: float, height: float, center: float, fwhm: float) -> float:
    return height / (1 + 4 * ((x - center) / fwhm) ** 2)


def _grid(first: float, last: float, step: float) -> List[float]:
    return [first + step * i for i in range(int(round((last - first) / step)))]


def _plot(app: tg.Session, x: Sequence[float], y: Sequence[float]) -> Any:
    app.new_project(force=True)
    t = app.create_table({"x": list(x), "y": list(y)}, name="T")
    return app.plot_xy(t, x_col="x", y_cols=["y"], style="line")


# ------------------------------------------------------------------ start positions (R14-labday-2)

AL_CENTERS = (38.475, 44.722, 65.101, 78.235, 82.442)
AL_HEIGHTS = (100, 47, 22, 24, 7)
AL_WIDTHS = (0.2, 0.22, 0.25, 0.28, 0.3)


def _al_pattern(share: float, counts: float, step: float, seed: int) -> Tuple[List[float], List[float]]:
    rnd = random.Random(seed)
    x = _grid(30, 90, step)
    y = []
    for v in x:
        s = 100.0
        for c, h, w in zip(AL_CENTERS, AL_HEIGHTS, AL_WIDTHS):
            h *= counts / 100
            s += share * _lorentz(v, h, c, w) + (1 - share) * _gauss(v, h, c, w)
        y.append(round(rnd.gauss(s, math.sqrt(s))))
    return x, y


@pytest.mark.parametrize("share", [0.0, 0.5, 0.8])
@pytest.mark.parametrize("counts", [3000, 30000])
def test_requested_peaks_are_the_separate_ones(tg_app: tg.Session, share: float, counts: float) -> None:
    """A peak just below 8 % of the strongest one was left out, and the strongest one split in two."""
    for step, seed in ((0.02, 1), (0.02, 2), (0.05, 3)):
        g = _plot(tg_app, *_al_pattern(share, counts, step, seed))
        for profile in ("Gauss", "PseudoVoigt"):
            r = tg_app.analyze_peaks(
                graph=g, curve=0, profile=profile, baseline="linear", peak_count=5, plot_curve=False
            )
            centers = [p["center"] for p in r["peaks"]]
            assert centers == pytest.approx(AL_CENTERS, abs=0.03), (step, seed, profile)


@pytest.mark.parametrize("bump", [0.0, 5.0])
def test_a_shoulder_is_found_before_a_small_bump(tg_app: tg.Session, bump: float) -> None:
    """The second of two requested peaks is the strong shoulder, not a bump of 5 % far away."""
    rnd = random.Random(4)
    x = _grid(0, 40, 0.05)
    for shoulder in (45.0, 30.0):
        y = [
            10 + _gauss(v, 100, 15, 2) + _gauss(v, shoulder, 17, 2) + _gauss(v, bump, 32, 2) + rnd.gauss(0, 0.3)
            for v in x
        ]
        r = tg_app.analyze_peaks(graph=_plot(tg_app, x, y), curve=0, profile="Gauss", baseline="constant", peak_count=2)
        assert [p["center"] for p in r["peaks"]] == pytest.approx([15, 17], abs=0.15), shoulder


# ------------------------------------------------------------------ integration (R14-guiday-1)

XRD = ((38.45, 800, 0.2826), (44.7, 400, 0.3532), (65.1, 250, 0.471))
G_AREA = math.sqrt(math.pi / (4 * LN2))


def _xrd(slope: float, sigma: float = 2.0, shape: Any = _gauss) -> Tuple[List[float], List[float]]:
    rnd = random.Random(1)
    x = _grid(20, 80, 0.05)
    return x, [30 + slope * v + sum(shape(v, h, c, w) for c, h, w in XRD) + rnd.gauss(0, sigma) for v in x]


def _areas(app: tg.Session, x: Sequence[float], y: Sequence[float], **kw: Any) -> Any:
    r = app.analyze_peaks(graph=_plot(app, x, y), curve=0, integrate=True, **kw)
    return app.table(r["integration_table"]).get_data_dict()


def test_integration_does_not_collect_a_sloping_background(tg_app: tg.Session) -> None:
    true = [h * w * G_AREA for _, h, w in XRD]
    for baseline in ("constant", "linear"):
        for slope in (0.0, 0.1, 0.2, 0.5, -0.2):
            t = _areas(tg_app, *_xrd(slope), profile="Gauss", baseline=baseline, peak_count=3)
            # the constant is wrong by up to 10 counts under the third peak at 0.5 counts/deg
            steep = baseline == "constant" and abs(slope) > 0.2
            for got, want in zip(t["IntegratedArea"], true):
                assert got == pytest.approx(want, rel=0.18 if steep else 0.07), (baseline, slope)
            assert t["AreaPercent"] == pytest.approx([46.6, 29.1, 24.3], abs=4 if steep else 2), (baseline, slope)


def test_integration_after_a_noisy_linear_baseline(tg_app: tg.Session) -> None:
    """The line went above the noise at the ends; the constant that the fit found was left out."""
    rnd = random.Random(7)
    x = _grid(0, 100, 0.05)
    peaks = ((20, 100, 1.0), (45, 50, 1.5), (75, 40, 2.0))
    y = [20 + sum(_gauss(v, h, c, w) for c, h, w in peaks) + rnd.gauss(0, 4) for v in x]
    for baseline in ("linear", "constant"):
        t = _areas(tg_app, x, y, profile="Gauss", baseline=baseline, peak_count=3)
        want = [h * w * G_AREA for _, h, w in peaks]
        assert t["IntegratedArea"] == pytest.approx(want, abs=12), baseline


def test_integration_keeps_the_tails_of_a_peak(tg_app: tg.Session) -> None:
    """Without a slope, the whole tail counts, whatever profile was fitted."""
    x = _grid(0, 100, 0.05)
    y = [_lorentz(v, 100, 50, 1.0) for v in x]
    whole = 100 * math.atan(100.0)  # -50 .. 50 of a Lorentz peak of this width
    for profile in ("Lorentz", "Gauss", "PseudoVoigt"):
        t = _areas(tg_app, x, y, profile=profile, baseline="none", peak_count=1)
        assert t["IntegratedArea"][0] == pytest.approx(whole, rel=0.002), profile
    # an exponential decay on one side
    y = [0.0 if v < 20 else 100 * math.exp(-(v - 20) / 5) * (1 - math.exp(-(v - 20) / 0.5)) for v in x]
    t = _areas(tg_app, x, y, profile="Gauss", baseline="none", peak_count=1)
    assert t["IntegratedArea"][0] == pytest.approx(0.05 * sum(y), rel=0.002)


# ------------------------------------------------------------------ baseline curve (R14-guiday-2)


@pytest.mark.parametrize("baseline, subtract", [("constant", False), ("constant", True), ("linear", True)])
def test_drawn_baseline_is_the_fitted_one(tg_app: tg.Session, baseline: str, subtract: bool) -> None:
    rnd = random.Random(6)
    x = _grid(0, 60, 0.1)
    y = [100 + _gauss(v, 500, 20, 2) + _gauss(v, 300, 40, 3) + rnd.gauss(0, 20) for v in x]
    g = _plot(tg_app, x, y)
    r = tg_app.analyze_peaks(
        graph=g,
        curve=0,
        profile="Gauss",
        baseline=baseline,
        peak_count=2,
        plot_baseline=True,
        subtract_baseline=subtract,
    )
    title = g.info()["layers"][0]["curves"][-1]["title"]
    table, _, column = title.partition("_")
    drawn = tg_app.table(table).get_column(column)
    assert "ベースライン" in title and len(drawn) == len(x)
    for p in r["peaks"]:
        at = min(range(len(x)), key=lambda i: abs(x[i] - p["center"]))
        assert drawn[at] == pytest.approx(p["baseline"], abs=0.1)
        assert baseline == "linear" or drawn[at] == pytest.approx(100, abs=4)


# ------------------------------------------------------------------ fit_label (R14-regr13-2)


@pytest.mark.parametrize("language", ["en", "ja"])
def test_fit_label_is_not_given_to_the_baseline(torigraph_exe: Any, language: str) -> None:
    word = {"en": "Baseline", "ja": "ベースライン"}[language]
    x = _grid(0, 20, 0.1)
    y = [1 + _gauss(v, 5, 7, 2) + _gauss(v, 4, 14, 2) for v in x]
    with tg.launch(exe_path=str(torigraph_exe), headless=True, language=language) as app:
        for count in (1, 2):
            g = _plot(app, x, y)
            for label in ("First sum", "Second sum"):
                app.analyze_peaks(graph=g, curve=0, peak_count=count, plot_baseline=True, fit_label=label)
                layer = g.info()["layers"][0]
                titles = [c["title"] for c in layer["curves"]]
                lines = dict(s.split("}", 1) for s in layer["legend_text"].split("\n") if "}" in s)
                named = [int(k[3:]) for k, v in lines.items() if v.strip() == label]
                base = [i + 1 for i, s in enumerate(titles) if "_" + word in s]
                assert len(named) == 1 and base and named[0] not in base, (count, lines, titles)
                fitted = titles[named[0] - 1]
                table, _, column = fitted.partition("_")
                # the curve named by the caller has the height of the data, the baseline has not
                assert max(app.table(table).get_column(column)) > 4, (count, fitted)
                # a figure without Japanese text gets English names, whatever the language
                assert lines["\\c{%d" % base[-1]].strip().startswith((word, "Baseline")), lines

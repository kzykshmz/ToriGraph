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

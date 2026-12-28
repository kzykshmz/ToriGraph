"""Image regression of every graph made by the built-in sample datasets.

Each sample (``app.list_sample_datasets()``) is loaded into an empty project with
``auto_plot=True``; every graph window is exported as PNG at ``GALLERY_DPI`` and compared
with its golden baseline using a 1-pixel shift-tolerant diff (sub-pixel font placement
passes, a missing label, line or symbol does not).

Files
-----
* Baselines: ``python/tests/goldens/sample_gallery/<sample>__<graph>.png``
  (override with ``TORIGRAPH_GALLERY_GOLDEN_DIR``).  At 96 dpi a graph is ~320 px square
  and ~20 KB, so the whole gallery stays well under 1 MB.
* Output: ``python/tests/_output/sample_gallery/`` (override the parent with
  ``TORIGRAPH_TEST_OUTPUT_DIR``): ``actual/`` holds this run's exports; for each mismatch
  ``diff/<key>_diff.png`` (red = unexplained, orange = within the 1 px tolerance) and
  ``diff/<key>_compare.png`` (expected | actual | diff).

Baselines
---------
* Missing baseline: the export is stored as the new baseline and the test is skipped with
  the list of created files.
* ``TORIGRAPH_UPDATE_GOLDENS=1``: all baselines are rewritten (the tests skip).
* Thresholds: ``TORIGRAPH_GALLERY_MAX_DIFF`` (fraction of unexplained pixels, default
  0.0001 = 0.01 %, about 25 px of a 520 px graph) and ``TORIGRAPH_GALLERY_CHANNEL_TOL`` (default 64 of 255).

The ToriGraph process uses a temporary settings ini, the Japanese UI and ``QT_FONT_DPI=96``
so user preferences and the screen scale do not leak into the images.

Settling: right after ``load_sample_dataset`` a deferred layout pass can still change the
graph (seen 2026-12-07 on 088556e7: ``tds_hydrogen_3rates`` exported 520x484 instead of
520x497 in about 1 of 3 immediate exports; never after a 0.2 s wait).  The test therefore
waits ``TORIGRAPH_GALLERY_SETTLE`` seconds (default 0.5) before exporting.
"""

from __future__ import annotations

import os
import re
import shutil
import time
from pathlib import Path
from typing import Iterator, List

import pytest

import torigraph as tg
from visual_regression import (
    array_backend_missing,
    compare_shift_tolerant,
    diff_heatmap_array,
    ink_ratio_array,
    load_rgb_array,
    save_rgb_array,
    side_by_side_array,
)

pytestmark = [pytest.mark.app, pytest.mark.visual]

TESTS_DIR = Path(__file__).resolve().parent
GALLERY_DPI = 96
GRAPH_TYPES = {"MultiLayer", "Graph3D"}
GOLDEN_DIR = Path(
    os.environ.get("TORIGRAPH_GALLERY_GOLDEN_DIR") or TESTS_DIR / "goldens" / "sample_gallery"
)
OUTPUT_DIR = Path(os.environ.get("TORIGRAPH_TEST_OUTPUT_DIR") or TESTS_DIR / "_output") / (
    "sample_gallery"
)
MAX_UNEXPLAINED_RATIO = float(os.environ.get("TORIGRAPH_GALLERY_MAX_DIFF", "0.0001"))
CHANNEL_TOLERANCE = int(os.environ.get("TORIGRAPH_GALLERY_CHANNEL_TOL", "64"))
SETTLE_SECONDS = float(os.environ.get("TORIGRAPH_GALLERY_SETTLE", "0.5"))

# Kept static so every sample is its own test; test_gallery_covers_all_samples fails when
# the application gains or loses a sample and this list needs updating.
SAMPLE_IDS = (
    "tensile_alznmg",
    "tensile_temper_compare",
    "tensile_hydrogen_embrittlement",
    "fatigue_sn_curve",
    "fatigue_crack_growth_paris",
    "hall_petch_grain_size",
    "creep_curve_9cr1mo",
    "charpy_dbtt_curve",
    "vickers_age_hardening",
    "nanoindentation_load_depth",
    "cyclic_hysteresis_bauschinger",
    "fracture_toughness_jr_curve",
    "strain_rate_flow_stress",
    "tds_hydrogen_3rates",
    "xrd_aged_alloy",
    "arrhenius_diffusion",
    "ct_local_strain_map",
    "weibull_ceramics",
    "project_metal_mechanics_suite",
    "project_alznmg_he_research",
)


# Graphs whose Japanese text is drawn with BIZ UDPGothic: ToriGraph registers it as the
# substitute for Arial/Times etc. (ModernUiTheme installJapaneseGraphFontSubstitutes) only
# when the font is installed.  The baselines were drawn with the font of Japanese Windows
# (BIZ-UDGothicR.ttc, version 2.02).  Without it another face is used; the GitHub runner has
# another release (BIZUDPGothic-Regular.ttf, scripts/ci-install-biz-udpgothic.ps1).  There these
# graphs are not compared, and the test says so by skipping.
JA_FONT_GOLDEN_KEYS = frozenset(
    {
        "weibull_ceramics__WeibullPlot-Si3N4Weibull11",
        "project_metal_mechanics_suite__AlZnMgTemperPlot11",
        "project_alznmg_he_research__KissingerPlot11",
    }
)


def _biz_udpgothic_of_windows() -> bool:
    dirs = [Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts"]
    local = os.environ.get("LOCALAPPDATA")
    if local:
        dirs.append(Path(local) / "Microsoft" / "Windows" / "Fonts")
    return any((d / "BIZ-UDGothicR.ttc").is_file() for d in dirs)


def _updating() -> bool:
    return os.environ.get("TORIGRAPH_UPDATE_GOLDENS", "").strip() == "1"


def _file_key(sample_id: str, graph: str) -> str:
    return re.sub(r"[^0-9A-Za-z_.-]+", "_", f"{sample_id}__{graph}")


@pytest.fixture(scope="module")
def gallery_app(
    torigraph_exe: Path, tmp_path_factory: pytest.TempPathFactory
) -> Iterator[tg.Session]:
    why = array_backend_missing()
    if why:
        pytest.skip(f"sample gallery comparison unavailable: {why}")
    if OUTPUT_DIR.exists():
        shutil.rmtree(OUTPUT_DIR, ignore_errors=True)
    (OUTPUT_DIR / "actual").mkdir(parents=True, exist_ok=True)
    settings_ini = tmp_path_factory.mktemp("gallery_settings") / "settings.ini"
    with pytest.MonkeyPatch.context() as mp:
        mp.setenv("TORIGRAPH_NO_OLE_REGISTER", "1")
        mp.setenv("TORIGRAPH_SETTINGS_INI", os.fspath(settings_ini))
        mp.setenv("QT_FONT_DPI", "96")
        with tg.launch(
            exe_path=torigraph_exe, headless=True, language="ja", timeout=90.0
        ) as app:
            yield app


def _graph_names(app: tg.Session) -> List[str]:
    return sorted(
        str(w["name"]) for w in app.list_windows() if w.get("type") in GRAPH_TYPES and w.get("name")
    )


def test_gallery_covers_all_samples(gallery_app: tg.Session) -> None:
    listed = [str(d.get("id")) for d in gallery_app.list_sample_datasets()]
    unknown = sorted(set(listed) - set(SAMPLE_IDS))
    gone = sorted(set(SAMPLE_IDS) - set(listed))
    assert not unknown and not gone, (
        f"Update SAMPLE_IDS in {Path(__file__).name}: new samples {unknown}, removed {gone}"
    )


@pytest.mark.parametrize("sample_id", SAMPLE_IDS)
def test_sample_gallery_matches_golden(gallery_app: tg.Session, sample_id: str) -> None:
    gallery_app.new_project(force=True)
    res = gallery_app.load_sample_dataset(sample_id, auto_plot=True)
    assert res.get("ok", True), f"load_sample_dataset({sample_id!r}) failed: {res!r}"
    graphs = _graph_names(gallery_app)
    assert graphs, f"sample {sample_id!r} produced no graph window (result {res!r})"
    time.sleep(SETTLE_SECONDS)  # let deferred layout passes finish (see module docstring)
    gallery_app.info()  # a round trip: queued events before it have been processed

    created: List[str] = []
    failures: List[str] = []
    no_ja_font: List[str] = []
    for graph in graphs:
        key = _file_key(sample_id, graph)
        if key in JA_FONT_GOLDEN_KEYS and not _biz_udpgothic_of_windows() and not _updating():
            no_ja_font.append(key)
            continue
        actual_path = OUTPUT_DIR / "actual" / f"{key}.png"
        gallery_app.graph(graph).export(actual_path, dpi=GALLERY_DPI)
        assert actual_path.is_file(), f"export of {graph} wrote nothing"
        actual = load_rgb_array(actual_path)
        ink = ink_ratio_array(actual)
        if ink < 0.002:
            failures.append(f"{key}: export is blank (ink {ink:.3%}): {actual_path}")
            continue

        golden_path = GOLDEN_DIR / f"{key}.png"
        if _updating() or not golden_path.is_file():
            save_rgb_array(golden_path, actual)
            created.append(golden_path.name)
            continue

        expected = load_rgb_array(golden_path)
        if expected.shape != actual.shape:
            compare = OUTPUT_DIR / "diff" / f"{key}_compare.png"
            save_rgb_array(compare, side_by_side_array(expected, actual))
            failures.append(
                f"{key}: size changed {expected.shape[1]}x{expected.shape[0]} -> "
                f"{actual.shape[1]}x{actual.shape[0]} (expected | actual: {compare})"
            )
            continue
        metrics, unexplained, plain = compare_shift_tolerant(
            actual, expected, channel_tolerance=CHANNEL_TOLERANCE, shift_px=1
        )
        if metrics.unexplained_pixel_ratio > MAX_UNEXPLAINED_RATIO:
            heat = diff_heatmap_array(expected, unexplained, plain)
            diff_path = save_rgb_array(OUTPUT_DIR / "diff" / f"{key}_diff.png", heat)
            compare = save_rgb_array(
                OUTPUT_DIR / "diff" / f"{key}_compare.png",
                side_by_side_array(expected, actual, heat),
            )
            failures.append(
                f"{key}: {metrics.summary()} > {MAX_UNEXPLAINED_RATIO:.4%}\n"
                f"    diff: {diff_path}\n    expected | actual | diff: {compare}"
            )

    if failures:
        extra = f"\n(baselines created: {', '.join(created)})" if created else ""
        pytest.fail(
            f"{sample_id}: {len(failures)} of {len(graphs)} graph(s) differ from "
            f"{GOLDEN_DIR}\n" + "\n".join(failures) + extra,
            pytrace=False,
        )
    notes: List[str] = []
    if no_ja_font:
        notes.append(
            f"{len(no_ja_font)} of {len(graphs)} graph(s) not compared, "
            f"no BIZ-UDGothicR.ttc of Windows: {', '.join(no_ja_font)}"
        )
    if created:
        why = "TORIGRAPH_UPDATE_GOLDENS=1" if _updating() else "baseline missing"
        notes.append(f"{why}: wrote {len(created)} baseline(s) to {GOLDEN_DIR}: {', '.join(created)}")
    if notes:
        pytest.skip("; ".join(notes))

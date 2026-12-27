"""Every default that ``app.describe_api`` documents is what the server really uses.

Each method is called twice on the same project: once without its optional parameters and once
with the documented defaults written out. The answer and the resulting project must be equal.
"""

from __future__ import annotations

import json
import math
import re
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any, Dict, List, Tuple

import torigraph as tg

# Not callable twice in a test: clipboard, dialogs, files, settings of the application, or
# defaults that only say how long / how fast to wait.
NOT_COMPARED = {
    "app.batch",
    "app.check_updates",
    "app.delete_style_preset",
    "app.grab_gui_diagnostic",
    "app.import_csv",
    "app.import_xlsx",
    "app.open_project",
    "app.save_project",
    "app.save_style_preset",
    "app.set_language",
    "app.set_ui_style",
    "digitizer.extract",
    "graph.copy_image",
    "graph.copy_ole",
    "gui.click",
    "gui.key",
    "gui.record_start",
    "gui.record_stop",
    "gui.replay",
    "gui.screenshot",
    "gui.tree",
}

G: Dict[str, Any] = {"graph": "G"}
T: Dict[str, Any] = {"table": "T"}
M: Dict[str, Any] = {"matrix": "M"}

# method -> the parameters without which the call makes no sense
CALLS: Dict[str, Dict[str, Any]] = {
    "analysis.analyze_peaks": G,
    "analysis.batch_peaks": {**T, "x_col": "x", "y_cols": ["y", "y2"]},
    "analysis.compare_datasets": {**G, "model": "Gauss"},
    "analysis.compare_models": {**G, "models": ["Linear", "Gauss"]},
    "analysis.fit_global": {**G, "model": "Gauss", "shared_params": []},
    "analysis.fit_implicit_odr": {**T, "x_col": "cos", "y_col": "sin"},
    "analysis.fit_linear": G,
    "analysis.fit_logistic": {"table": "Classes", "x_col": "score", "y_col": "state"},
    "analysis.fit_mlr": {**T, "x_cols": ["x", "y2"], "y_col": "y"},
    "analysis.fit_nonlinear": {**G, "model": "Gaussian"},
    "analysis.fit_piecewise": G,
    "analysis.fit_polynomial": G,
    "analysis.fit_quantile": G,
    "analysis.fit_robust": G,
    "analysis.fit_surface_3d": M,
    "analysis.fit_york": {**T, "x_col": "x", "y_col": "y", "x_err_col": "e", "y_err_col": "e"},
    "app.load_sample_dataset": {},
    "app.set_focus_hud": {},
    "curvemath.arrhenius": {"table": "Rates"},
    "curvemath.average_curves": G,
    "curvemath.bragg_convert": {"values": [43.32, 50.45, 74.13]},
    "curvemath.differentiate": G,
    "curvemath.eis_fit": {"table": "Impedance"},
    "curvemath.eval": G,
    "curvemath.fill_between": G,
    "curvemath.integrate": G,
    "curvemath.interpolate": G,
    "curvemath.intersections": G,
    "curvemath.kissinger": {
        "heating_rates": [5, 10, 20, 40],
        "peak_temps": [285, 298, 312, 327],
    },
    "curvemath.kocks_mecking": G,
    "curvemath.lookup_xy": {**G, "x": 3.1},
    "curvemath.normalize": G,
    "curvemath.offset_yield": G,
    "curvemath.polygon_area": G,
    "curvemath.subtract_line": {**G, "x1": 0, "y1": 10, "x2": 10, "y2": 15},
    "curvemath.tauc": {"table": "Absorption"},
    "curvemath.vasp_band_dos": {"band_table": "T", "dos_table": "T"},
    "curvemath.vasp_bands": T,
    "curvemath.vasp_dos": T,
    "curvemath.xrd_analyze": {"graph": "Xrd"},
    "gadget.attach": {**G, "x_min": 1.0, "x_max": 5.0},
    "gadget.query": G,
    "graph.add_arrow": {**G, "x1": 1, "y1": 5, "x2": 3, "y2": 9},
    "graph.add_error_band": {**G, "curve": 0, "err": "e"},
    "graph.add_inset": {**G, "x_min": 0.0, "x_max": 2.0},
    "graph.add_inset_layer": {**G, "x_min": 0.0, "x_max": 2.0},
    "graph.add_layer": G,
    "graph.add_linked_layer": G,
    "graph.add_reference_line": G,
    "graph.add_shaded_band": {**G, "x": [0, 9], "y_low": [2, 2], "y_high": [5, 5]},
    "graph.add_text": {**G, "text": "Yield point"},
    "graph.apply_frame_preset": G,
    "graph.apply_palette": G,
    "graph.apply_series_scheme": G,
    "graph.apply_style_preset": G,
    "graph.arrange_layers": G,
    "graph.auto_layout": G,
    "graph.auto_place_legend": G,
    "graph.clear_reference_lines": G,
    "graph.drop_columns": {**G, **T, "cols": ["e"]},
    "graph.export": {**G, "path": "defaults.png"},
    "graph.export_ole": G,
    "graph.fit_page_to_layers": G,
    "graph.fix_layout": G,
    "graph.inspect": G,
    "graph.mask_region": {**G, "x_min": 4.0, "x_max": 5.0},
    "graph.merge_graphs": {"graphs": ["G", "Xrd"]},
    "graph.move_curve": {**G, "curve": 1},
    "graph.remove_marker": {**G, "id": 2},
    "graph.set_3d_options": {"graph": "Surface", "colormap": "viridis"},
    "graph.set_aspect_ratio": G,
    "graph.set_axis": {**G, "title": "Strain"},
    "graph.set_axis_break": {**G, "start": 4, "end": 6},
    "graph.set_category_labels": {**G, "labels": ["a", "b"]},
    "graph.set_colorbar": {"graph": "Map", "title": "I"},
    "graph.set_curve_style": {**G, "color": "#0072B2"},
    "graph.set_curve_visible": {**G, "curve": 0},
    "graph.set_grid": G,
    "graph.set_legend": {**G, "position": "top_left"},
    "graph.set_page_size": {**G, "width": 120, "height": 80},
    "graph.set_panel_labels": G,
    "graph.set_stack_offsets": G,
    "graph.step_zoom_history": G,
    "graph.sync_axis_color": {**G, "curve": 1},
    "graph.to_python": G,
    "gui.layout_lint": {},
    "gui.ui_lint": {},
    "matrix.analyze_2d_peaks": M,
    "matrix.create": {"name": "New"},
    "matrix.fft2d": M,
    "matrix.filter2d": M,
    "plot.3d_function": {"formula": "sin(x)*cos(y)"},
    "plot.3d_matrix": M,
    "plot.3d_xyz": {**T, "x_col": "x", "y_col": "y", "z_col": "y2"},
    "plot.add_curve": {**G, **T, "x_col": "x", "y_col": "e"},
    "plot.add_error_bars": {**G, "curve": 0, "err_col": "e"},
    "plot.box": {**T, "cols": ["y", "y2"]},
    "plot.color_scatter": T,
    "plot.density2d": T,
    "plot.function": {"formula": "sin(x)"},
    "plot.histogram": {**T, "cols": ["y", "y2"]},
    "plot.histogram_cumulative": T,
    "plot.matrix": M,
    "plot.pareto": {"table": "Survival", "category_col": "t", "value_col": "event"},
    "plot.polar": T,
    "plot.pole_figure": {"table": "Pole"},
    "plot.remove_curve": G,
    "plot.stacked_bars": {**T, "x_col": "x", "y_cols": ["y", "y2"]},
    "plot.vectors": {**T, "cols": ["x", "y", "y2", "e"]},
    "plot.violin": {**T, "cols": ["y", "y2"]},
    "plot.waterfall": {**T, "x_col": "x", "y_cols": ["y", "y2"]},
    "plot.xy": {**T, "x_col": "x", "y_cols": ["y"]},
    "signal.coherence": {**T, "x_col": "x", "y1_col": "y", "y2_col": "y2"},
    "signal.decimate": G,
    "signal.envelope": G,
    "signal.fft": G,
    "signal.fft_filter": G,
    "signal.fsd": G,
    "signal.iir_filter": {"graph": "Fast"},
    "signal.savgol_derivative": G,
    "signal.smooth": G,
    "signal.stft": G,
    "signal.wavelet_cwt": G,
    "signal.wavelet_denoise": G,
    "signal.welch_psd": G,
    "stats.anova_oneway": {**T, "cols": ["y", "y2", "e"]},
    "stats.anova_twoway": {"table": "Factors"},
    "stats.bland_altman": T,
    "stats.clustering": {**T, "cols": ["y", "y2"]},
    "stats.confidence_ellipse": G,
    "stats.correlation": T,
    "stats.kaplan_meier": {"table": "Survival"},
    "stats.nonparametric": {**T, "cols": ["y", "y2"]},
    "stats.normality": T,
    "stats.outlier": T,
    "stats.paired_plot": T,
    "stats.passing_bablok": T,
    "stats.pca": {**T, "cols": ["y", "y2", "e"]},
    "stats.probability_plot": T,
    "stats.roc": {"table": "Classes", "score_cols": ["score"]},
    "stats.weibull": T,
    "table.add_column": {**T, "name": "New"},
    "table.column_stats": {**T, "col": "y"},
    "table.create": {"name": "New"},
    "table.export_csv": {**T, "path": "defaults.csv"},
    "table.get_column_data": {**T, "col": "y"},
    "table.paste_tsv": {**T, "text": "A\tB\n0.5\t1.5\n2.5\t3.5"},
    "table.set_formula": {**T, "col": "e", "formula": 'col("y")*2'},
    "table.sort": T,
    "workbook.add_sheet": {"book": "Book", "name": "S2"},
    "workbook.attach_sheet": {"book": "Book", "table": "T"},
    "workbook.create": {"name": "NewBook"},
}

# Defaults that cannot be told apart from leaving the parameter out, with the reason.
SKIPPED_DEFAULTS = {
    # only an echo in the answer; the gadget is the same
    ("gadget.attach", "type"),
}

_N = 40
_X = [0.25 * (i + 1) for i in range(_N)]
_WIGGLE = [0.3 * math.sin(7.0 * v) for v in _X]
_DEG = math.pi / 180
TABLES: Dict[str, Dict[str, List[Any]]] = {
    "T": {
        "x": _X,
        "y": [1 + v + w + 9 * math.exp(-((v - 5) ** 2)) for v, w in zip(_X, _WIGGLE)],
        "y2": [14 - v - 2 * w for v, w in zip(_X, _WIGGLE)],
        "e": [0.4 + 0.05 * (i % 5) for i in range(_N)],
        "cos": [3 + math.cos(v) for v in _X],
        "sin": [2 + math.sin(v) for v in _X],
    },
}
EXTRA_TABLES: Dict[str, Dict[str, List[Any]]] = {
    "Rates": {
        "T": [300.0 + 5 * i for i in range(20)],
        "k": [1e5 * math.exp(-6000 / (300 + 5 * i)) for i in range(20)],
    },
    "Absorption": {
        "nm": [400.0 + 5 * i for i in range(40)],
        "a": [1e4 * max(0.0, 1240 / (400 + 5 * i) - 2.2) ** 0.5 for i in range(40)],
    },
    "Impedance": {
        "f": [10 ** (5 - 0.1 * i) for i in range(50)],
        "re": [
            10 + 100 / (1 + (2 * math.pi * 10 ** (5 - 0.1 * i) * 1e-4) ** 2) for i in range(50)
        ],
        "im": [
            -100 * (2 * math.pi * 10 ** (5 - 0.1 * i) * 1e-4)
            / (1 + (2 * math.pi * 10 ** (5 - 0.1 * i) * 1e-4) ** 2)
            for i in range(50)
        ],
    },
    "Pole": {
        "alpha": [15.0 * (i // 12) for i in range(84)],
        "beta": [30.0 * (i % 12) for i in range(84)],
        "I": [1 + math.cos(30 * (i % 12) * _DEG) ** 2 for i in range(84)],
    },
    "Survival": {"t": [5.0, 8, 9, 12, 15, 20], "event": [1, 1, 0, 1, 0, 1]},
    "Classes": {"state": [0, 0, 1, 0, 1, 1, 0, 1], "score": [1.0, 2, 3, 4, 5, 6, 2.5, 7]},
    "Factors": {
        "a": ["p", "p", "p", "p", "q", "q", "q", "q"],
        "b": ["u", "u", "v", "v", "u", "u", "v", "v"],
        "r": [1.0, 1.2, 2.1, 2.0, 3.3, 3.1, 5.0, 5.4],
    },
    "XrdData": {
        "two_theta": [40 + 0.1 * i for i in range(400)],
        "I": [
            5 + sum(900 * math.exp(-(((40 + 0.1 * i) - p) / 0.3) ** 2) for p in (43.3, 50.4, 74.1))
            for i in range(400)
        ],
    },
    "FastData": {
        "t": [0.001 * i for i in range(200)],
        "s": [math.sin(30 * 0.001 * i) + 0.2 * math.sin(2000 * 0.001 * i) for i in range(200)],
    },
}


def _fixture(app: tg.Session, method: str, base: Dict[str, Any]) -> None:
    app.call("app.new_project", force=True)
    app.create_table(TABLES["T"], name="T")
    app.plot_xy("T", "x", ["y", "y2"], graph_name="G")
    names = {v for v in base.values() if isinstance(v, str)} | set(base.get("graphs", []))
    for name in names & set(EXTRA_TABLES):
        app.create_table(EXTRA_TABLES[name], name=name)
    if "Xrd" in names:
        app.create_table(EXTRA_TABLES["XrdData"], name="XrdData")
        app.plot_xy("XrdData", "two_theta", ["I"], graph_name="Xrd")
    if "Fast" in names:
        app.create_table(EXTRA_TABLES["FastData"], name="FastData")
        app.plot_xy("FastData", "t", ["s"], graph_name="Fast")
    if names & {"M", "Map"}:
        m = app.create_matrix(12, 12, name="M", x_min=-2, x_max=2, y_min=-2, y_max=2)
        m.set_formula("exp(-(x*x+y*y))")
        if "Map" in names:
            app.call("plot.matrix", matrix="M", graph_name="Map")
    if "Surface" in names:
        app.call("plot.3d_function", formula="sin(x)*cos(y)", graph_name="Surface")
    if "Book" in names:
        app.call("workbook.create", name="Book")
    if method == "graph.arrange_layers":
        app.call("graph.add_layer", graph="G")
    elif method == "graph.clear_reference_lines":
        app.call("graph.add_reference_line", graph="G", orientation="horizontal", value=5)
        app.call("graph.add_shaded_band", graph="G", x=[0, 9], y_low=[2, 2], y_high=[5, 5])
    elif method == "graph.remove_marker":
        app.call("graph.add_text", graph="G", text="a", x=1, y=2)
    elif method == "graph.step_zoom_history":
        app.call("graph.set_axis", graph="G", axis="x", min=2, max=5)
    elif method == "gadget.query":
        app.call("gadget.attach", graph="G", type="roi_stats", x_min=1, x_max=5)


_VOLATILE_KEYS = {"undo_count", "elapsed_ms", "modified", "sciprj_xml", "ole_base64", "bytes"}
_VOLATILE_KEYS |= {"emf_base64", "ole_size", "ole_bytes", "emf_bytes", "sciprj_size"}
_DATE = re.compile(r"\d{4}[-/年]\s?\d{1,2}[-/月]\s?\d{1,2}.*?(?=\t|$)|\d{1,2}[:時]\d{2}[:分]\d{2}.*", re.M)


def _stable(value: Any) -> Any:
    if isinstance(value, dict):
        return {k: _stable(v) for k, v in value.items() if k not in _VOLATILE_KEYS}
    if isinstance(value, list):
        return [_stable(v) for v in value]
    return float(f"{value:.9g}") if isinstance(value, float) else value


def _outcome(
    app: tg.Session, tmp_path: Path, method: str, base: Dict[str, Any], extra: Dict[str, Any]
) -> Tuple[Any, List[str]]:
    _fixture(app, method, base)
    params = {**extra, **base}
    if "path" in params:
        params["path"] = str(tmp_path / params["path"])
    answer = _stable(app.call(method, **params))
    project = tmp_path / "state.sciprj"
    app.call("app.save_project", path=str(project), snapshot=True)
    lines = _DATE.sub("", project.read_text(encoding="utf-8")).splitlines()
    return answer, [ln for ln in lines if not ln.startswith(("geometry\t", "<ToriWinSize"))]


def _documented_defaults(spec: Dict[str, Any]) -> Dict[str, Any]:
    out = {}
    for p in spec["params"]:
        if p.get("required") or p.get("default") in (None, "", []):
            continue
        out[p["name"]] = p["default"]
    return out


def _difference(a: Tuple[Any, List[str]], b: Tuple[Any, List[str]]) -> str:
    if a[0] != b[0]:
        return f"answer {json.dumps(a[0])[:300]} != {json.dumps(b[0])[:300]}"
    lines = [f"{x!r} != {y!r}" for x, y in zip(a[1], b[1]) if x != y]
    return f"project ({len(a[1])}/{len(b[1])} lines): " + "; ".join(lines[:3])[:400]


def test_every_documented_default_is_well_formed(tg_app: tg.Session) -> None:
    types = {"int": int, "float": (int, float), "bool": bool, "str": str, "list": list}
    wrong = []
    for spec in tg_app.describe_api()["methods"]:
        for p in spec["params"]:
            default = p.get("default")
            kinds = [types.get(k) for k in re.split(r"\|(?![^\[]*\])", str(p.get("type", "")))]
            if default is None or None in kinds:
                continue
            if not any(
                isinstance(default, k) and not (isinstance(default, bool) and k is not bool)
                for k in kinds
            ):
                wrong.append((spec["method"], p["name"], p["type"], default))
            elif p.get("enum") and default != "" and str(default) not in map(str, p["enum"]):
                wrong.append((spec["method"], p["name"], p["enum"], default))
    assert not wrong, json.dumps(wrong, indent=1, ensure_ascii=False)


def _compare(
    app: tg.Session, tmp_path: Path, work: List[Tuple[str, Dict[str, Any]]], wrong: Dict[str, str]
) -> None:
    """Take calls from the shared list until it is empty."""
    tmp_path.mkdir()
    while True:
        try:
            method, extra = work.pop()
        except IndexError:
            break
        try:
            omitted = _outcome(app, tmp_path, method, CALLS[method], {})
            written = _outcome(app, tmp_path, method, CALLS[method], extra)
        except tg.TransportError:
            raise
        except tg.ToriGraphError as err:
            wrong[method] = str(err)
            continue
        if omitted != written:
            wrong[method] = _difference(omitted, written)
    app.call("app.new_project", force=True)


def test_server_applies_every_documented_default(
    tg_app: tg.Session, torigraph_exe: Path, tmp_path: Path
) -> None:
    specs = {s["method"]: s for s in tg_app.describe_api()["methods"]}
    with_defaults = {m for m, s in specs.items() if _documented_defaults(s)}
    assert with_defaults - set(CALLS) == NOT_COMPARED & with_defaults, "add new methods to CALLS"
    work = []
    for method, base in CALLS.items():
        extra = {
            name: value
            for name, value in _documented_defaults(specs[method]).items()
            if name not in base and (method, name) not in SKIPPED_DEFAULTS
        }
        if extra:
            work.append((method, extra))
    wrong: Dict[str, str] = {}
    # some 140 projects are made twice: shared out among three applications
    with tg.launch(exe_path=torigraph_exe, headless=True, language="ja") as second, tg.launch(
        exe_path=torigraph_exe, headless=True, language="ja"
    ) as third, ThreadPoolExecutor(3) as pool:
        runs = [
            pool.submit(_compare, app, tmp_path / str(i), work, wrong)
            for i, app in enumerate((tg_app, second, third))
        ]
        for run in runs:
            run.result()
    assert not wrong, json.dumps(wrong, indent=1, ensure_ascii=False)

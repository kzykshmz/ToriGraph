"""Regression tests for the JSON-RPC server and the Python SDK transport / data coercion."""

from __future__ import annotations

import ast
import inspect
import os
import re
import shutil
import socket
import subprocess
import sys
import threading
import types
import warnings
from datetime import timedelta
from decimal import Decimal
from fractions import Fraction
from pathlib import Path
from typing import Any, Dict, List, Set, Tuple
from unittest import mock

import pytest

from test_describe_api_defaults import CALLS, _fixture
from test_review_fit import NOT_FOR, parameters_read_by_the_server

import torigraph as tg
from torigraph.client import (
    _coerce_1d_sequence,
    _coerce_2d_matrix,
    _coerce_tabular_input,
    _sanitize_for_json,
    _TcpTransport,
)

FAILING_STEP = {"method": "table.get_info", "params": {"table": "no such table"}}


def _set_cell(table: str) -> Dict[str, Any]:
    return {"method": "table.set_cell", "params": {"table": table, "row": 0, "col": 0, "value": 1}}


def _failed_batch(app: tg.Session, first: Dict[str, Any]) -> None:
    res = app.call("app.batch", commands=[first, FAILING_STEP])
    assert res["ok"] is False and res["rolled_back"] is True


def _assert_unsaved(app: tg.Session) -> None:
    with pytest.raises(tg.ToriGraphError, match="unsaved changes"):
        app.call("app.new_project", force=False)


# --------------------------------------------------------------------------- app.batch rollback


def test_rolled_back_batch_keeps_unsaved_changes(tg_app: tg.Session, tmp_path: Path) -> None:
    tg_app.call("app.new_project", force=True)
    try:
        # untitled project
        tg_app.create_table({"x": [1.0, 2.0]}, name="Unsaved")
        _failed_batch(tg_app, _set_cell("Unsaved"))
        _assert_unsaved(tg_app)

        # project on disk: unmodified stays unmodified, modified stays modified
        tg_app.call("app.save_project", path=str(tmp_path / "日本語 p.sciprj"))
        _failed_batch(tg_app, _set_cell("Unsaved"))
        tg_app.call("table.set_cell", table="Unsaved", row=1, col=0, value=7)
        _failed_batch(tg_app, _set_cell("Unsaved"))
        _assert_unsaved(tg_app)
        assert tg_app.call("table.get_column_data", table="Unsaved", col=0)["data"] == [1.0, 7.0]
    finally:
        tg_app.call("app.new_project", force=True)


def test_rolled_back_batch_keeps_saved_project_unmodified(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    tg_app.call("app.new_project", force=True)
    tg_app.create_table({"x": [1.0, 2.0]}, name="Saved")
    tg_app.call("app.save_project", path=str(tmp_path / "saved.sciprj"))
    _failed_batch(tg_app, _set_cell("Saved"))
    tg_app.call("app.new_project", force=False)  # nothing to lose: accepted


def test_rolled_back_batch_on_emptied_project_is_still_modified(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """The rollback paths without a snapshot (no window / one untouched table) as well."""
    path = str(tmp_path / "p.sciprj")
    tg_app.call("app.new_project", force=True)
    try:
        tg_app.create_table({"x": [1.0]}, name="T")
        tg_app.call("app.save_project", path=path)
        tg_app.call("app.close_window", name="T")
        _failed_batch(tg_app, {"method": "table.create", "params": {"name": "Tmp"}})
        assert tg_app.info()["window_count"] == 0
        _assert_unsaved(tg_app)

        tg_app.call("table.create", name="Blank", rows=3, cols=2)
        _failed_batch(tg_app, _set_cell("Blank"))
        assert tg_app.info()["window_count"] == 1
        _assert_unsaved(tg_app)
    finally:
        tg_app.call("app.new_project", force=True)


# --------------------------------------------------------------------------- large responses


def test_tcp_response_larger_than_the_request_limit_is_accepted() -> None:
    """The 64 MiB limit is the server's limit for requests; its responses may be larger."""
    size = 65 * 1024 * 1024
    srv = socket.create_server(("127.0.0.1", 0))

    def serve() -> None:
        conn, _ = srv.accept()
        with conn:
            conn.recv(4096)  # rpc.auth
            conn.sendall(b'{"jsonrpc": "2.0", "id": 0, "result": {"authenticated": true}}\n')
            conn.sendall(b"x" * size + b"\n" + b"next\n")
            while conn.recv(4096):  # until the client closes
                pass

    th = threading.Thread(target=serve, daemon=True)
    th.start()
    transport = _TcpTransport("127.0.0.1", srv.getsockname()[1], timeout=30.0, token="t")
    try:
        assert len(transport.recv_line()) == size
        assert transport.recv_line() == b"next"
    finally:
        transport.close()
        th.join(10)
        srv.close()


def test_large_matrix_can_be_read_back(tg_app: tg.Session) -> None:
    np = pytest.importorskip("numpy")
    n = 2000
    m = tg_app.create_matrix(n, n)
    try:
        m.set_formula("sin(i*1.234)*cos(j*0.777)/3")
        arr = m.to_numpy()  # > 64 MiB of JSON
        assert arr.shape == (n, n)
        i, j = 1999, 1234
        assert arr[i, j] == pytest.approx(
            np.sin((i + 1) * 1.234) * np.cos((j + 1) * 0.777) / 3, abs=1e-9
        )
        assert tg_app.usable
    finally:
        tg_app.call("app.close_window", name=m.name)


# --------------------------------------------------------------------------- repeated column names


def _columns(data: Any, **kwargs: Any) -> Dict[str, List[Any]]:
    cols, order, *_ = _coerce_tabular_input(data, **kwargs)
    assert list(cols) == order
    return cols


def test_dataframe_with_repeated_column_names_keeps_every_column() -> None:
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame([[1, 2, 3], [4, 5, 6]], columns=["A", "B", "A"])
    assert _columns(df) == {"A": [1, 4], "B": [2, 5], "A 1": [3, 6]}
    # the generated name does not take the name of a real column
    df = pd.DataFrame([[1, 2, 3]], columns=["A", "A", "A 1"])
    assert _columns(df) == {"A": [1], "A 2": [2], "A 1": [3]}
    # names that are equal only as text, and an index named like a column
    assert _columns(pd.DataFrame([[1, 2]], columns=[1, "1"])) == {"1": [1], "1 1": [2]}
    df = pd.DataFrame({"t": [7, 8]}, index=pd.Index([0, 1], name="t"))
    assert _columns(df) == {"t": [0, 1], "t 1": [7, 8]}
    # col_names still renames by position
    df = pd.DataFrame([[1, 2]], columns=["A", "A"])
    assert _columns(df, col_names=["p", "q"]) == {"p": [1], "q": [2]}


def test_mapping_keys_equal_as_text_keep_every_column() -> None:
    assert _columns({1: [10], "1": [20]}) == {"1": [10], "1 1": [20]}


def test_dataframe_is_not_a_column_of_values() -> None:
    pd = pytest.importorskip("pandas")
    with pytest.raises(TypeError, match="1D sequence"):
        _coerce_1d_sequence(pd.DataFrame({"a": [1, 2]}))


def test_repeated_column_names_reach_the_table(tg_app: tg.Session) -> None:
    pd = pytest.importorskip("pandas")
    df = pd.DataFrame([[1, 2, 3], [4, 5, 6]], columns=["A", "B", "A"])
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        table = tg_app.create_table(df)
    try:
        assert table.get_data_dict() == {"A": [1, 4], "B": [2, 5], "A 1": [3, 6]}
    finally:
        tg_app.call("app.close_window", name=table.name)


# --------------------------------------------------------------------------- graph.to_python


def _run_redraw_script(app: tg.Session, code: str) -> None:
    """Run a graph.to_python script inside the session of the test."""
    fake = types.ModuleType("torigraph")
    fake.__dict__.update(tg.__dict__)
    fake.connect_or_launch = lambda *_a, **_k: app  # type: ignore[attr-defined]
    with mock.patch.dict(sys.modules, {"torigraph": fake}):
        exec(compile(code, "redraw.py", "exec"), {"__name__": "__main__"})


# Not a setting, or not visible: page/window geometry follows the screen, symSkip="1" is the default.
_NOT_COMPARED = re.compile(
    r"ToriFrameSize|ToriWinSize|creation_time|LayerCanvasSize|geometry\t|ToriAxisLocks|"
    r"ToriLayerFrames|"
    r"ToriAutoAxisTitles|MediumTicks|symSkip=\"1\"/|ToriAxisTickStep|^g\t\d|CustomZRange"
)


def _visible_part(line: str, color_mapped: bool) -> str:
    """Drop what the graph does not show: the look of absent symbols, an automatic tick step."""
    f = line.split("\t")
    if f[0] == "scale":
        f[4] = f[5] = ""  # 0 = automatic; the script writes the step in use
    elif f[0] in ("curve", "FunctionCurve"):
        style = 9 if f[0] == "curve" else len(f) - 14
        if f[style] == "0" or color_mapped:
            f[style + 1] = f[style + 2] = ""
        if f[style] == "0":
            f[style - 1] = ""
        if f[0] == "curve":
            f[16 if f[3] in ("0", "1", "2", "13") else 15] = ""  # line ends
    line = re.sub(r'(?<=[":;]\d:)(\d+,\d+),\d+,\d+', r"\1", "\t".join(f))  # symbol opacity
    return re.sub(r'(sym="0") symsize="\d+"', r"\1", line)


def _project_lines(app: tg.Session, tmp_path: Path) -> Set[str]:
    """What the project file says about the graph, one setting per line, floats to 5 digits."""
    path = tmp_path / "state.sciprj"
    app.call("app.save_project", path=str(path), snapshot=True)
    text = path.read_text(encoding="utf-8")
    text = re.sub(
        r"-?\d+\.\d{6,}", lambda m: f"{float(m.group()):.5g}", text[text.index("<multiLayer>") :]
    )
    text = re.sub(r'legendRel[XY]="[^"]*"', "", text)
    mapped = "<ToriPointColorMap" in text
    return {_visible_part(s, mapped) for s in text.splitlines() if not _NOT_COMPARED.search(s)}


def _new_plot(app: tg.Session, kind: str) -> str:
    app.call("app.new_project", force=True)
    x = [float(i) for i in range(1, 11)]
    t = app.create_table(
        {
            "x": x,
            "y": [v**1.5 for v in x],
            "y2": [70.0 - 5 * v + (-1) ** int(v) for v in x],
            "y3": [20.0 + 3 * v for v in x],
            "e": [0.5 + v / 10 for v in x],
            "lab": [f"L{int(v)}" for v in x],
        },
        name="C",
    )
    if kind in ("line_symbol", "vertical_bars", "horizontal_bars", "area"):
        return app.plot_xy(t, "x", ["y", "y2"], style=kind, graph_name="g").name
    if kind == "double_y":
        return app.plot_double_y(t, "x", "y", "y2", graph_name="g").name
    if kind == "histogram":
        return app.plot_histogram(t, cols=["y", "y3"], graph_name="g").name
    if kind == "pareto":
        app.call("plot.pareto", table="C", category_col="lab", value_col="y", graph_name="g")
    elif kind == "pie":
        app.call("plot.pie", table="C", col="y", label_col="lab", graph_name="g")
    elif kind in ("box", "violin"):
        app.call(f"plot.{kind}", table="C", cols=["y", "y2"], graph_name="g")
    elif kind == "heatmap":
        app.create_matrix(name="M", data=[[float(i * j) for j in range(8)] for i in range(6)])
        app.call("plot.matrix", matrix="M", graph_name="g")
    elif kind == "color_scatter":
        return app.plot_color_scatter(t, x="x", y="y", z="y3", graph_name="g").name
    elif kind == "polar":
        return app.plot_polar(t, "x", "y", graph_name="g").name
    elif kind == "function":
        return app.plot_function("sin(x)", 0, 10, graph_name="g").name
    else:
        raise ValueError(kind)
    return "g"


_AXIS, _CURVE, _GRID = "graph.set_axis", "graph.set_curve_style", "graph.set_grid"
_VISIBLE = ("graph.set_curve_visible", {"curve": 0, "visible": False})
_PALETTE = ("graph.apply_palette", {"palette": "Okabe-Ito"})
_ADD_Y3 = {"table": "C", "x_col": "x", "y_col": "y3"}
REDRAW_SETTINGS: Dict[str, List[Tuple[str, Dict[str, Any]]]] = {
    "line_symbol": [
        ("graph.set_title", {"title": "T", "font_size": 17, "color": "#00aa55"}),
        (_AXIS, {"axis": "y", "title": "Q", "title_color": "#ff0000"}),
        (_AXIS, {"axis": "y", "minor_ticks": 4}),
        (_AXIS, {"axis": "x", "minor_ticks": 0}),
        (_AXIS, {"axis": "y", "tick_format": "e", "precision": 2}),
        (_AXIS, {"axis": "y", "divide_by": 10, "prefix": "a", "suffix": "%"}),
        (_AXIS, {"axis": "y", "show_ticks": False}),
        (_AXIS, {"axis": "x", "label_rotation": 45}),
        (_AXIS, {"axis": "top", "title": "TT", "show_labels": True}),
        (_AXIS, {"axis": "x", "axes_linewidth": 4}),
        (_GRID, {"x_major": True, "y_major": True, "color": "#cccccc", "style": "solid", "width": 3}),
        (_GRID, {"x_major": True, "x_minor": True, "minor_color": "#ff00ff", "minor_width": 2}),
        ("graph.set_aspect_ratio", {"ratio": 1.5, "keep": True}),
        ("graph.set_panel_labels", {"pattern": "(%a)", "font_pt": 15}),
        ("graph.set_legend", {"text": "only text"}),
        ("graph.set_legend", {"visible": False}),
        ("graph.add_reference_line", {"value": 30, "style": "solid", "color": "#112233", "width": 3}),
        ("graph.add_reference_line", {"value": 30, "fill_to_axis": True, "fill_color": "#40ff0000"}),
        (
            "graph.add_arrow",
            {"x1": 2, "y1": 60, "x2": 8, "y2": 30, "width": 2, "style": "dash", "color": "#ff0000"},
        ),
        (
            "graph.add_arrow",
            {"x1": 2, "y1": 60, "x2": 8, "y2": 30, "head_length": 20, "filled": False},
        ),
        ("graph.add_text", {"text": "a\nb", "x": 3, "y": 50, "frame": 1, "angle": 33}),
        ("graph.add_text", {"text": "a", "x": 3, "y": 9, "bold": True, "bg_color": "#ffff00"}),
        (_CURVE, {"curve": 0, "label": "Sample A"}),
        (_CURVE, {"curve": 0, "alpha": 60}),
        (_CURVE, {"curve": 0, "marker": "o", "symbol_hollow": True}),
        ("plot.add_error_bars", {"table": "C", "err_col": "e", "curve": 1, "color": "#ff0000"}),
        ("graph.set_page_size", {"width": 120, "height": 80, "unit": "mm", "dpi": 300}),
        _VISIBLE,
        _PALETTE,
    ],
    "vertical_bars": [_PALETTE, _VISIBLE, (_CURVE, {"curve": 0, "fill_color": "#40ff0000"})],
    "horizontal_bars": [_PALETTE, (_CURVE, {"curve": 1, "ls": "dash", "color": "#ff0000"})],
    "area": [_PALETTE, (_CURVE, {"curve": 0, "fill_color": "#40ff0000"})],
    "histogram": [(_CURVE, {"curve": 0, "color": "#ff0000", "lw": 3}), _PALETTE],
    "pareto": [(_CURVE, {"curve": 0, "color": "#00aa00"})],
    "pie": [(_CURVE, {"curve": 0, "color": "#ff0000", "lw": 3.5, "ls": "dash"}), _VISIBLE],
    "box": [(_CURVE, {"curve": 0, "color": "#ff0000", "lw": 3}), _VISIBLE],
    "violin": [_VISIBLE],
    "heatmap": [_VISIBLE, (_AXIS, {"axis": "x", "minor_ticks": 4})],
    "color_scatter": [_VISIBLE, (_CURVE, {"curve": 0, "marker": "s", "ms": 13})],
    "double_y": [_VISIBLE, (_AXIS, {"axis": "right", "title": "R", "minor_ticks": 1})],
    "polar": [(_CURVE, {"curve": 0, "color": "#ff0000", "lw": 4})],
    "function": [(_CURVE, {"curve": 0, "color": "#ff0000", "ls": "dash", "label": "f"})],
}


@pytest.mark.parametrize("kind", list(REDRAW_SETTINGS))
def test_redraw_script_restores_every_setting(
    tg_app: tg.Session, tmp_path: Path, kind: str
) -> None:
    """Each setting: what it changed in the project is there again after running the script."""
    _new_plot(tg_app, kind)
    plain = _project_lines(tg_app, tmp_path)
    lost = {}
    for method, params in [("", {}), *REDRAW_SETTINGS[kind]]:
        graph = _new_plot(tg_app, kind)
        if method:
            tg_app.call(method, graph=graph, **params)
        wanted = _project_lines(tg_app, tmp_path)
        code = tg_app.call("graph.to_python", graph=graph)["code"]
        assert "# 未再現" not in code, (method, params)
        tg_app.call("app.new_project", force=True)
        _run_redraw_script(tg_app, code)
        missing = (wanted - plain if method else set()) - _project_lines(tg_app, tmp_path)
        if missing:
            lost[f"{method} {params}"] = sorted(missing)
    assert not lost


def test_redraw_script_restores_bar_fill_and_inset_curves(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    def fills() -> List[str]:
        rows = [ln.split("\t") for ln in _project_lines(tg_app, tmp_path) if ln.startswith("curve\t")]
        return sorted(row[2] + row[13] for row in rows)

    for kind in ("vertical_bars", "histogram", "pareto"):
        graph = _new_plot(tg_app, kind)
        tg_app.call("graph.apply_palette", graph=graph, palette="Okabe-Ito")
        wanted = fills()
        code = tg_app.call("graph.to_python", graph=graph)["code"]
        tg_app.call("app.new_project", force=True)
        _run_redraw_script(tg_app, code)
        assert fills() == wanted, kind

    graph = _new_plot(tg_app, "line_symbol")
    tg_app.call("graph.add_inset_layer", graph=graph, x_min=2, x_max=5, y_min=1, y_max=20)
    tg_app.call(_CURVE, graph=graph, layer=1, curve=1, color="#ff0000", lw=4)

    def layers() -> List[List[Any]]:
        info = tg_app.call("graph.get_info", graph=graph)
        return [[(c["title"], c["color"]) for c in la["curves"]] for la in info["layers"]]

    wanted_layers = layers()
    assert [len(la) for la in wanted_layers] == [2, 2]
    code = tg_app.call("graph.to_python", graph=graph)["code"]
    tg_app.call("app.new_project", force=True)
    _run_redraw_script(tg_app, code)
    assert layers() == wanted_layers


def test_redraw_script_lists_what_it_cannot_restore(tg_app: tg.Session, tmp_path: Path) -> None:
    def notes(graph: str) -> List[str]:
        code = tg_app.call("graph.to_python", graph=graph)["code"]
        return [ln for ln in code.splitlines() if ln.startswith("# 未再現")]

    graph = _new_plot(tg_app, "line_symbol")
    tg_app.call("graph.apply_frame_preset", graph=graph, preset="open_l")
    tg_app.call("plot.add_error_bars", graph=graph, table="C", err_col="e", curve=0)
    assert notes(graph) == []
    # the minus side switched off, as the error bar page of the curve dialog does
    path = tmp_path / "one_sided.sciprj"
    tg_app.call("app.save_project", path=str(path), snapshot=True)
    text = path.read_text(encoding="utf-8")
    one_sided = re.sub(r"(?m)^(ErrorBars\t.*\t)1(\t\d+)\s*$", r"\g<1>0\2", text)
    assert one_sided != text
    path.write_text(one_sided, encoding="utf-8")
    tg_app.open_project(str(path), force=True)
    assert [("片側だけのエラーバー" in ln) for ln in notes(graph)] == [True]
    tg_app.call("app.new_project", force=True)


# --------------------------------------------------------------------------- documented defaults


def test_band_colour_without_alpha_stays_translucent(tg_app: tg.Session) -> None:
    def alphas(**kw: Any) -> List[str]:
        out = []
        for method, args in (
            ("graph.add_shaded_band", {"x": [1, 3], "y_low": [2, 2], "y_high": [40, 50]}),
            ("curvemath.fill_between", {"curve_a": 0, "curve_b": 1}),
        ):
            graph = _new_plot(tg_app, "line_symbol")
            tg_app.call(method, graph=graph, **args, **kw)
            code = tg_app.call("graph.to_python", graph=graph)["code"]
            out += re.findall(r"add_shaded_band\(.*alpha=(\d+)", code)
        return out

    assert alphas() == ["55", "55"]
    assert alphas(color="#4C78A8") == ["55", "55"]
    assert alphas(color="steelblue") == ["55", "55"]
    assert alphas(color="#804C78A8") == ["128", "128"]
    assert alphas(color="#4C78A8", alpha=200) == ["200", "200"]


def test_omitted_second_curve_is_not_the_first(tg_app: tg.Session) -> None:
    graph = _new_plot(tg_app, "line_symbol")
    both = tg_app.call("curvemath.intersections", graph=graph, curve_a=0, curve_b=1)
    assert both["count"] == 1
    for kw in ({}, {"curve_a": 0}, {"curve_b": 1}, {"curve_a": 1}):
        res = tg_app.call("curvemath.intersections", graph=graph, **kw)
        assert res["count"] == both["count"], kw


def test_export_formats_match_the_catalogue(tg_app: tg.Session, tmp_path: Path) -> None:
    graph = _new_plot(tg_app, "line_symbol")
    spec = {p["name"]: p for p in tg_app.describe_api(method="graph.export")["params"]}
    for fmt in spec["format"]["enum"]:
        path = tmp_path / f"out_{fmt}"
        res = tg_app.call("graph.export", graph=graph, path=str(path), format=fmt, dpi=72)
        assert Path(res["path"]).stat().st_size > 0, fmt
    for name in ("out.gif", "out"):
        with pytest.raises(tg.ToriGraphError, match="png") as err:
            tg_app.call("graph.export", graph=graph, path=str(tmp_path / name))
        assert err.value.code == -32602
        assert not (tmp_path / name).exists()
    res = tg_app.call("graph.export", graph=graph, path=str(tmp_path / "out.eps"))
    assert res["path"].endswith("out.eps.pdf") and "PDF" in res["warning"]


def test_documented_sdk_defaults_are_the_real_ones(tg_app: tg.Session) -> None:
    """A default in 'sdk_method' is the SDK's own, unless the SDK leaves it to the server (None)."""
    classes = {n: o for n, o in vars(tg.client).items() if inspect.isclass(o)}
    wrong = []
    checked = 0
    for spec in tg_app.describe_api()["methods"]:
        m = re.fullmatch(r"(\w+)\.(\w+)\((.*)\)", spec["sdk_method"])
        assert m, spec["sdk_method"]
        cls, func, args = m.groups()
        if func == "call":
            continue
        real = inspect.signature(getattr(classes[cls], func)).parameters
        doc = ast.parse(f"def f({args}): pass").body[0].args  # type: ignore[attr-defined]
        pairs = list(zip(doc.args[len(doc.args) - len(doc.defaults) :], doc.defaults))
        pairs += [(a, d) for a, d in zip(doc.kwonlyargs, doc.kw_defaults) if d is not None]
        for arg, node in pairs:
            p = real.get(arg.arg)
            if p is None or p.default is None or p.default is inspect.Parameter.empty:
                continue
            checked += 1
            if ast.literal_eval(node) != p.default:
                wrong.append((spec["method"], arg.arg, ast.literal_eval(node), p.default))
    assert checked > 100
    assert not wrong


# --------------------------------------------------------------------------- input value types


def test_longdouble_does_not_hang_the_sdk() -> None:
    """np.longdouble.item() is np.longdouble again; the conversion recursed without end."""
    pytest.importorskip("numpy")
    code = (
        "import numpy as np\n"
        "from torigraph.client import _coerce_1d_sequence, _coerce_2d_matrix, _sanitize_for_json\n"
        "a = np.array([.1, 2, np.nan], np.longdouble)\n"
        "assert _coerce_1d_sequence(a) == [.1, 2.0, None]\n"
        "assert _coerce_2d_matrix(a.reshape(1, 3)) == [[.1, 2.0, None]]\n"
        "assert _sanitize_for_json({'a': [a[0]], 'b': a, 'c': a[1]}) =="
        " {'a': [.1], 'b': [.1, 2.0, None], 'c': 2.0}\n"
        "try: _sanitize_for_json(np.clongdouble(1j))\n"
        "except TypeError: pass\n"
    )
    subprocess.run(
        [sys.executable, "-c", code],
        check=True,
        timeout=60,
        cwd=Path(__file__).resolve().parents[1],
    )


def test_numpy_dates_of_every_unit_arrive_as_dates() -> None:
    np = pytest.importorskip("numpy")
    want = ["1970-03-01T09:00:00", "1970-03-05T12:00:00", None]
    for unit in ("ps", "ns", "us", "ms", "s", "m", "h"):
        a = np.array(["1970-03-01T09:00", "1970-03-05T12:00", "NaT"], f"datetime64[{unit}]")
        rec = np.zeros(3, [("t", a.dtype), ("y", float)])
        rec["t"] = a
        assert _coerce_1d_sequence(a) == want, unit
        assert _coerce_1d_sequence(list(a)) == want, unit
        assert _coerce_1d_sequence(a.reshape(3, 1)) == want, unit
        assert _coerce_tabular_input(rec)[0]["t"] == want, unit
        assert _coerce_tabular_input(np.column_stack([a, a]))[0]["X"] == want, unit
        assert _sanitize_for_json({"data": a, "one": a[0]}) == {"data": want, "one": want[0]}, unit
        with pytest.raises(ValueError, match="numeric"):
            _coerce_2d_matrix(a[:2].reshape(1, 2))
    assert _coerce_1d_sequence(np.array(["2026-03-01"], "M8[D]")) == ["2026-03-01"]


def test_numbers_without_a_json_form_are_sent_as_doubles() -> None:
    values = [Decimal("1.25"), Decimal("NaN"), Fraction(1, 4), 10**20, True]
    assert _coerce_1d_sequence(values) == [1.25, None, 0.25, 10**20, True]
    assert _sanitize_for_json({"lim": values[:3]}) == {"lim": [1.25, None, 0.25]}


def test_masked_constant_is_an_empty_cell() -> None:
    np = pytest.importorskip("numpy")
    assert _coerce_1d_sequence([1.0, np.ma.masked]) == [1.0, None]
    assert _coerce_2d_matrix([[1.0, np.ma.masked]]) == [[1.0, None]]


def _unsupported_values() -> List[Any]:
    out: List[Any] = [[1 + 2j], [timedelta(seconds=90)], [b"a"], [[1, 2], [3, 4]], [{"a": 1}], [object()]]
    try:
        import numpy as np
    except ImportError:
        return out
    out += [np.array([1 + 2j]), np.array([b"a"]), np.zeros(2, [("a", float), ("b", int)])]
    # the bare count of a duration has lost its unit
    out += [np.array([5], f"timedelta64[{u}]") for u in ("ns", "us", "s", "D", "M")]
    out += [[np.timedelta64(5, "ns")]]
    return out


def test_unsupported_values_are_refused_before_anything_is_created(tg_app: tg.Session) -> None:
    def names() -> Set[str]:
        return {str(w["name"]) for w in tg_app.list_windows()}

    before = names()
    for bad in _unsupported_values():
        if isinstance(bad[0], list):  # valid 2-D data for plot_xy
            with pytest.raises(TypeError):
                tg_app.create_table({"x": [1.0, 2.0], "c": bad})
            assert names() == before
            continue
        for create, args, kwargs in (
            (tg_app.create_table, ({"x": [1.0], "c": bad},), {}),
            (tg_app.plot_xy, (), {"x": [1.0] * len(bad), "y": bad}),
            (tg_app.create_matrix, ([[1.0, bad[0]]],), {}),
        ):
            with pytest.raises((TypeError, ValueError)) as info:
                create(*args, **kwargs)
            assert "JSON serializable" not in str(info.value), repr(bad)
            assert names() == before, repr(bad)


def test_ns_dates_reach_a_datetime_column(tg_app: tg.Session) -> None:
    np = pytest.importorskip("numpy")
    a = np.array(["2026-03-01T09:00", "2026-03-05T12:00"], "datetime64[ns]")
    tb = tg_app.create_table({"t": a, "y": [1, 2]})
    try:
        assert tb.get_column("t") == ["2026-03-01T09:00:00", "2026-03-05T12:00:00"]
        tb.set_column("t", a, mode="datetime")
        assert [str(v)[:16].replace(" ", "T") for v in tb.get_column("t")] == ["2026-03-01T09:00", "2026-03-05T12:00"]
    finally:
        tg_app.call("app.close_window", name=tb.name)


# --------------------------------------------------------------------------- shared session, files


def test_session_can_be_shared_by_threads(tg_app: tg.Session) -> None:
    tables = [tg_app.create_table({"x": [i, i + 0.5]}).name for i in range(4)]
    errors: List[BaseException] = []

    def work(i: int) -> None:
        try:
            for _ in range(25):
                got = tg_app.call("table.get_column_data", table=tables[i], col=0, rpc_timeout=20)
                assert got["data"] == [i, i + 0.5]
        except BaseException as exc:
            errors.append(exc)

    threads = [threading.Thread(target=work, args=(i,), daemon=True) for i in range(4)]
    for t in threads:
        t.start()
    for t in threads:
        t.join(60)
    if not tg_app.usable:
        tg_app.reconnect()
    for name in tables:
        tg_app.call("app.close_window", name=name)
    assert not errors


@pytest.mark.parametrize("name", ["fig.pdf", "fig.png", "fig"])
def test_to_pptx_refuses_another_file_type(name: str, tmp_path: Path) -> None:
    pytest.importorskip("pptx")
    from torigraph.pptx import export_graphs_to_pptx

    with pytest.raises(ValueError, match=r"\.pptx"):
        export_graphs_to_pptx(mock.Mock(), tmp_path / name, ["Graph1"])
    assert not list(tmp_path.iterdir())


# --------------------------------------------------------------------------- command line


@pytest.mark.parametrize(
    "options", [["--headless", "-x"], ["--execute", "--headless"], ["--headless", "-x", "--"]]
)
def test_execute_option_runs_a_python_script(
    torigraph_exe: Path, tmp_path: Path, options: List[str]
) -> None:
    script = tmp_path / "日本 語.py"
    script.write_text("import sys\nprint('ran', sys.argv[1:])\nsys.exit(7)\n", encoding="utf-8")
    res = subprocess.run(
        [str(torigraph_exe), *options, str(script), "a", "b c"], capture_output=True, timeout=60
    )
    assert b"ran ['a', 'b c']" in res.stdout and res.returncode == 7


def test_execute_option_skips_a_py_exe_in_scripts(torigraph_exe: Path, tmp_path: Path) -> None:
    """micromamba leaves a py.exe that cannot start in the Scripts folder of an environment."""
    system = Path(os.environ["SystemRoot"]) / "System32"
    scripts = tmp_path / "env" / "Scripts"
    scripts.mkdir(parents=True)
    shutil.copy(system / "where.exe", scripts / "py.exe")
    script = tmp_path / "s.py"
    script.write_text("print('started')\n", encoding="utf-8")
    env = {k: v for k, v in os.environ.items() if k.upper() != "TORIGRAPH_PYTHON_EXECUTABLE"}
    env["PATH"] = os.pathsep.join([str(scripts), str(Path(sys.executable).parent), env["PATH"]])
    res = subprocess.run(
        [str(torigraph_exe), "--headless", "-x", str(script)], capture_output=True, timeout=60, env=env
    )
    assert b"started" in res.stdout and res.returncode == 0, res.stderr


def test_execute_option_reports_a_failing_script(torigraph_exe: Path, tmp_path: Path) -> None:
    script = tmp_path / "bad.txt"
    script.write_text("nosuchfunction(((\n", encoding="utf-8")
    res = subprocess.run(
        [str(torigraph_exe), "--headless", "-x", str(script)], capture_output=True, timeout=60
    )
    assert res.returncode == 1 and b"bad.txt" in res.stderr


# --------------------------------------------------------------------------- the frame of a redraw


def _frames(app: tg.Session, graph: str) -> List[Any]:
    layers = app.call("graph.inspect", graph=graph)["layers"]
    return [la["canvas_rect_px"] for la in layers]


@pytest.mark.parametrize("preset", ["isij_85mm", "lab_slide_83mm", "slide_28pt", None])
@pytest.mark.parametrize("second", ["none", "right_axis", "linked_layer"])
def test_redraw_script_keeps_the_frame(tg_app: tg.Session, second: str, preset: Any) -> None:
    app = tg_app
    try:
        graph = _new_plot(app, "double_y" if second == "right_axis" else "line_symbol")
        if second == "linked_layer":
            app.call("graph.add_linked_layer", graph=graph)
            app.call("plot.add_curve", graph=graph, table="C", x_col="x", y_col="y3", layer=1)
        if preset:
            app.call("graph.apply_style_preset", graph=graph, preset=preset)
        else:
            app.call("graph.set_page_size", graph=graph, width=120, height=80, unit="mm", dpi=300)
        before = _frames(app, graph)
        code = app.call("graph.to_python", graph=graph)["code"]
        app.call("app.new_project", force=True)
        _run_redraw_script(app, code)
        after = _frames(app, graph)
        assert len(after) == len(before)
        for (x0, y0, w0, h0), (x1, y1, w1, h1) in zip(before, after):
            # the size is stored to 0.1 mm; the place follows the axis labels as measured
            assert max(abs(w1 - w0), abs(h1 - h0)) <= 1, (before, after)
            assert max(abs(x1 - x0), abs(y1 - y0)) <= 4, (before, after)
    finally:
        app.call("app.new_project", force=True)


def test_page_size_can_fix_the_frame(tg_app: tg.Session) -> None:
    g = _new_plot(tg_app, "line_symbol")
    tg_app.call(
        "graph.set_page_size", graph=g, width=120, height=90, unit="mm", frame_width=60, frame_height=40
    )
    _, _, w, h = _frames(tg_app, g)[0]
    assert abs(w - 60 * 96 / 25.4) <= 1 and abs(h - 40 * 96 / 25.4) <= 1
    with pytest.raises(tg.RpcError, match="frame_width"):
        tg_app.call("graph.set_page_size", graph=g, width=120, height=90, frame_width=0)


# --------------------------------------------------------------------------- one action, one Undo


def _undo_all(app: tg.Session, **target: str) -> int:
    for n in range(200):
        try:
            res = app.call("app.undo", **target)
        except tg.RpcError:
            return n
        if not res["can_undo"]:
            return n + 1
    raise AssertionError("endless Undo")


@pytest.mark.parametrize("part", range(4))
def test_every_method_is_one_undo_step(tg_app: tg.Session, tmp_path: Path, part: int) -> None:
    app = tg_app
    bad = {}
    for method, base in list(CALLS.items())[part::4]:
        counts = []
        for run in (False, True):
            _fixture(app, method, base)
            params = dict(base)
            if "path" in params:
                params["path"] = str(tmp_path / params["path"])
            if run:
                app.call(method, **params)
            graphs = [
                w["name"]
                for w in app.call("app.list_windows")["windows"]
                if w["type"] == "MultiLayer"
            ]
            steps = {g: _undo_all(app, graph=g) for g in graphs}
            steps["(tables)"] = _undo_all(app, table="T")
            counts.append(steps)
        more = {k: n - counts[0].get(k, 0) for k, n in counts[1].items()}
        if any(n > 1 for n in more.values()):
            bad[method] = more
    app.call("app.new_project", force=True)
    assert not bad


def test_cumulative_histogram_is_one_undo_step(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    tg_app.create_table({"a": [float(i % 7) for i in range(60)]}, name="Raw")
    tables = len(tg_app.call("app.list_windows")["windows"])
    tg_app.call("plot.histogram_cumulative", table="Raw", col="a")
    tg_app.call("app.undo", table="Raw")
    left = [w for w in tg_app.call("app.list_windows")["windows"] if w["type"] == "Table"]
    assert len(left) == tables
    tg_app.call("app.new_project", force=True)


def test_undone_result_sheets_can_be_followed_by_new_work(tg_app: tg.Session) -> None:
    """The sheets that Undo took away were deleted twice when the next step ended the history."""
    _fixture(tg_app, "analysis.compare_models", {})
    tg_app.call("analysis.compare_models", graph="G", models=["Linear", "Gauss"])
    _undo_all(tg_app, table="T")
    tg_app.create_table({"x": [1.0]}, name="New")
    tg_app.call("app.new_project", force=True)
    assert tg_app.call("ping")["ok"]


# --------------------------------------------------------------------------- answers without silence


def test_unknown_parameters_are_reported(tg_app: tg.Session) -> None:
    app = tg_app
    app.call("app.new_project", force=True)
    with pytest.warns(UserWarning, match="'rows_2d' was ignored") as caught:
        app.create_matrix(name="M", rows_2d=[[1.0, 2.0], [3.0, 4.0]])
    assert caught[0].filename == __file__
    g = _new_plot(app, "line_symbol")
    with pytest.warns(UserWarning) as caught:
        res = app.call("graph.set_legend", graph=g, background="#ff0000", text_color="#00ff00")
    assert [str(w.message).split()[0] for w in caught] == ["'background'", "'text_color'"]
    assert len(res["param_warnings"]) == 2 and res["ok"] is True
    with pytest.warns(UserWarning, match=r"commands\[1\]: 'colour' was ignored"):
        app.batch(
            [
                {"method": "graph.set_title", "params": {"graph": g, "title": "T"}},
                {"method": "graph.set_title", "params": {"graph": g, "title": "T", "colour": "red"}},
            ]
        )
    app.call("app.new_project", force=True)


def test_every_method_reports_unknown_parameters(tg_app: tg.Session, tmp_path: Path) -> None:
    silent = []
    for method, base in CALLS.items():
        _fixture(tg_app, method, base)
        params = dict(base)
        if "path" in params:
            params["path"] = str(tmp_path / params["path"])
        with warnings.catch_warnings(record=True) as caught:
            warnings.simplefilter("always")
            try:
                res = tg_app.call(method, no_such_option=1, **params)
            except tg.RpcError as exc:
                assert "no_such_option" in str(exc), method
                continue
        about = [str(w.message) for w in caught if "was ignored" in str(w.message)]
        if len(about) != 1 or len(res.get("param_warnings", [])) != 1:
            silent.append((method, about))
    tg_app.call("app.new_project", force=True)
    assert not silent


def test_known_parameters_and_aliases_give_no_warning(tg_app: tg.Session) -> None:
    api = {m["method"]: m for m in tg_app.describe_api()["methods"]}
    read = parameters_read_by_the_server()
    assert len(set(read) & set(api)) > 200
    wrong = {}
    for method in set(read) & set(api):
        known = {p["name"] for p in api[method]["params"]}
        expected = read[method] - known - set(NOT_FOR.get(method, "").split())
        if set(api[method]["aliases"]) != expected:
            wrong[method] = expected ^ set(api[method]["aliases"])
    assert not wrong
    _new_plot(tg_app, "line_symbol")
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        tg_app.call("graph.set_title", window="g", text="T")
        tg_app.call("graph.set_curve_style", graph_name="g", curve_index=0, linewidth=2, marker=None)
        tg_app.call("graph.set_title", graph="g", title="T", no_such_option=None)


_REASONS = "error message reason notice convergence_message formula_error formula_errors diagnostic_error".split()


def _degenerate(kind: str, column: List[Any]) -> List[Any]:
    text = any(isinstance(v, str) for v in column)
    if kind == "one row":
        return column[:1]
    if kind == "constant":
        return [column[0] if text else 1.0] * len(column)
    if kind == "text":
        return ["foo"] * len(column)
    return column if text else [-abs(v or 0) - 1 for v in column]  # "negative"


@pytest.mark.parametrize("kind", ["one row", "constant", "text", "negative"])
def test_ok_false_always_has_a_reason(tg_app: tg.Session, tmp_path: Path, kind: str) -> None:
    app = tg_app
    create = app.create_table
    seen, silent = 0, []

    def degenerate_table(data: Any = None, *args: Any, **kwargs: Any) -> Any:
        if isinstance(data, dict):
            data = {k: _degenerate(kind, v) for k, v in data.items()}
        return create(data, *args, **kwargs)

    with mock.patch.object(app, "create_table", degenerate_table):
        for method, base in CALLS.items():
            if not method.startswith(("analysis.", "curvemath.", "signal.", "stats.", "plot.")):
                continue
            params = dict(base)
            if "path" in params:
                params["path"] = str(tmp_path / params["path"])
            try:
                _fixture(app, method, base)
                res = app.call(method, **params)
            except tg.RpcError as exc:
                assert str(exc).strip()
                continue
            if res.get("ok") is False:
                seen += 1
                if not any(res.get(key) for key in _REASONS):
                    silent.append(method)
    app.call("app.new_project", force=True)
    assert not silent
    assert seen or kind == "text"


def test_unknown_status_words_of_a_survival_curve_are_explained(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    tg_app.create_table({"t": [1.0, 2.0, 3.0], "s": ["foo", "bar", "foo"]}, name="S")
    res = tg_app.call("stats.kaplan_meier", table="S", time_col="t", event_col="s")
    assert res["ok"] is False and res["error"]
    tg_app.call("app.new_project", force=True)


def test_failed_export_tells_the_reason(tg_app: tg.Session, tmp_path: Path) -> None:
    g = _new_plot(tg_app, "line_symbol")
    tg_app.call("graph.apply_style_preset", graph=g, preset="slide_28pt")
    with pytest.raises(tg.RpcError, match="dpi (or less|以下)"):
        tg_app.call("graph.export", graph=g, path=str(tmp_path / "big.png"), dpi=2400)
    tg_app.call("app.new_project", force=True)


# --------------------------------------------------------------------------- arguments that were dropped


def test_curve_eval_takes_the_operator_first(tg_app: tg.Session) -> None:
    """The documented call is curve_eval(graph_or_op, curve_a, curve_b, *, graph, op)."""
    tg_app.call("app.new_project", force=True)
    t = tg_app.create_table({"x": [1.0, 2.0, 3.0], "p": [6.0, 8.0, 10.0], "q": [2.0, 4.0, 5.0]})
    g = tg_app.plot_xy(t, "x", ["p", "q"])

    def values(*args: Any, **kwargs: Any) -> List[float]:
        table, _, column = tg_app.curve_eval(*args, **kwargs)["output_curve"].rpartition("_")
        out = tg_app.table(table).get_column(column)
        return [round(out[0], 6), round(out[-1], 6)]

    for op, want in {
        "add": [8.0, 15.0], "+": [8.0, 15.0], "sub": [4.0, 5.0], "MUL": [12.0, 50.0], "/": [3.0, 2.0],
    }.items():
        assert values(op, 0, 1, graph=g) == want, op
        assert values(op, 0, 1) == want, op  # active graph
        assert values(g, 0, 1, op=op) == want, op
        assert values(g.name, 0, 1, op=op) == want, op
        assert values(op=op, graph=g, curve_a=0, curve_b=1) == want, op
    assert values(g, 0, 1) == [4.0, 5.0]
    with pytest.raises(tg.RpcError, match="Unsupported curve math op 'zz'"):
        tg_app.curve_eval("zz", 0, 1, graph=g)
    with pytest.raises(TypeError, match="op"):
        tg_app.curve_eval("add", 0, 1, graph=g, op="mul")


def test_curve_names_the_column_of_a_table(tg_app: tg.Session) -> None:
    """table= with curve=: that Y column is analysed, or the call is refused."""
    tg_app.call("app.new_project", force=True)
    x = [float(i) for i in range(1, 11)]
    data = {"x": x, "y": [2 * v for v in x], "y2": [5 - 3 * v for v in x]}

    def graphs() -> int:
        return len(tg_app.list_windows("MultiLayer"))

    def slope(t: Any, **kw: Any) -> float:
        return round(tg_app.fit_linear(table=t, plot_curve=False, **kw)["slope"], 6)

    for plotted in (False, True):
        t = tg_app.create_table(data, long_names={"y2": "second"})
        if plotted:
            g = tg_app.plot_xy(t, "x", ["y", "y2"])
            g.set_curve_style(1, label="falling")
        before = graphs()
        for bad in ("nope", 2, -1):
            with pytest.raises(tg.RpcError, match="(?i)curve"):
                tg_app.fit_linear(table=t, curve=bad)
        with pytest.raises(tg.RpcError, match="y_col"):
            tg_app.fit_linear(table=t, y_col="y", curve="y2")
        assert graphs() == before  # nothing was plotted for a refused call
        assert slope(t) == 2.0
        assert slope(t, curve="y") == slope(t, curve=0) == 2.0
        for name in ("y2", f"{t.name}_y2", "Y2", "second", 1):
            assert slope(t, curve=name) == -3.0, (plotted, name)
        assert slope(t, curve="y2", x_col="x") == slope(t, curve="y2", y_col="y2") == -3.0
        assert slope(t, curve=0, y_col="y2") == -3.0
        if plotted:
            assert slope(t, curve="falling") == -3.0


def test_get_column_can_leave_masked_values_out(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    t = tg_app.create_table({"a": [10.0, 20.0, 30.0, 1000.0, 40.0], "s": list("vwxyz")})
    t.mask_rows([3])
    for compact in (False, True):
        kw: Dict[str, Any] = {"compact": compact}
        assert t.get_column("a", **kw) == [10.0, 20.0, 30.0, 1000.0, 40.0]
        # None in its place: the rows stay aligned with the other columns
        assert t.get_column("a", include_masked=False, **kw) == [10.0, 20.0, 30.0, None, 40.0]
        assert t.get_column("s", include_masked=False, **kw) == ["v", "w", "x", None, "z"]
    assert t.get_column("a", include_masked=False, start_row=2) == [30.0, None, 40.0]
    raw = tg_app.call("table.get_column_data", table=t.name, col="a", include_masked=False)
    assert raw["masked_rows"] == [3] and "masked" not in raw


def test_plot_style_applies_to_every_curve(tg_app: tg.Session) -> None:
    """color belongs to the same list as lw, ls, marker and ms."""
    tg_app.call("app.new_project", force=True)
    t = tg_app.create_table({"x": [10.0, 20.0, 30.0], "y": [1.0, 4.0, 9.0], "z": [3.0, 2.0, 1.0]})

    def styles(g: Any) -> Set[Any]:
        curves = g.info()["layers"][0]["curves"][:2]
        assert len(curves) == 2
        return {(str(c["color"]).lower(), c["line_width"]) for c in curves}

    assert styles(tg_app.plot_xy(t, "x", ["y", "z"], color="#ff0000", lw=3)) == {("#ff0000", 3)}
    assert styles(tg_app.plot_polar(t, "x", ["y", "z"], color="#ff0000", lw=3)) == {("#ff0000", 3)}
    assert len(styles(tg_app.plot_xy(t, "x", ["y", "z"], lw=3))) == 2  # automatic colours


def test_heatmap_of_a_2d_array(tg_app: tg.Session) -> None:
    """API.md: "Heat map of a matrix or a 2D array"."""
    np = pytest.importorskip("numpy")
    tg_app.call("app.new_project", force=True)
    want = [[1.0, 2.0, 3.0], [3.0, 4.0, 5.0]]
    inputs: List[Any] = [np.array(want), want, tuple(tuple(r) for r in want)]
    for i, data in enumerate(inputs):
        before = {w["name"] for w in tg_app.list_windows("Matrix")}
        plot = tg_app.plot_matrix if i % 2 else tg_app.plot_heatmap
        plot(data, graph_name=f"H{i}")
        (new,) = {w["name"] for w in tg_app.list_windows("Matrix")} - before
        assert tg_app.matrix(new).get_data() == want
    m = tg_app.create_matrix(want, name="Named")
    count = len(tg_app.list_windows("Matrix"))
    tg_app.plot_heatmap(m)
    tg_app.plot_heatmap("Named")
    assert len(tg_app.list_windows("Matrix")) == count
    with pytest.raises(tg.RpcError, match="Matrix not found"):
        tg_app.plot_heatmap("no such matrix")


def _api_rows(name: str) -> Dict[str, str]:
    text = (Path(tg.__file__).parents[1] / name).read_text(encoding="utf-8")
    rows = re.findall(r"^\| `(?:app|m)\.(\w+)\(.*?</sub> \| (.*) \|$", text, re.M)
    return {method: description for method, description in rows}


@pytest.mark.parametrize("doc", ["API.md", "API.ja.md"])
def test_api_reference_says_what_these_methods_do(doc: str) -> None:
    rows = _api_rows(doc)
    assert "`auto`" in rows["nonparametric"] and "Welch" in rows["nonparametric"]
    assert 'app.matrix(r["name"])' in rows["fft2d"]
    assert "`sigma`" in rows["filter2d"]


def test_reference_line_refuses_an_unknown_statistic(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    g = tg_app.plot_xy(x=[0.0, 1.0, 2.0, 3.0], y=[0.0, 1.0, 5.0, 10.0])
    for bad in ("average", "std", "zz"):
        with pytest.raises(tg.RpcError, match=r"stat_mode '%s' \(expected .*median" % bad):
            g.add_reference_line(stat_mode=bad)
    assert not g.info()["layers"][0].get("reference_lines")

    spec = {p["name"]: p for p in tg_app.describe_api("graph.add_reference_line")["params"]}
    assert spec["stat_mode"]["enum"] == ["constant", "mean", "median", "mean+sd", "mean-sd", "sd", "min", "max"]
    for word, value in {
        "constant": 7.0, "mean": 4.0, "Median": 3.0, "min": 0.0, "max": 10.0, "": 7.0,
        "sd": 4.546061, "Mean+SD": 8.546061, "mean - sd": -0.546061,
    }.items():
        g.add_reference_line(7.0, stat_mode=word)
        line = g.info()["layers"][0]["reference_lines"][-1]
        assert line["value"] == pytest.approx(value, abs=1e-5), word


def test_paste_format_scopes(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    t = tg_app.create_table({"x": [1.0, 2.0, 3.0], "y": [1.0, 4.0, 9.0]})
    a = tg_app.plot_xy(t, "x", "y", color="#ff0000")
    b = tg_app.plot_xy(t, "x", "y", color="#00ff00")
    a.copy_format()

    def color() -> str:
        return str(b.info()["layers"][0]["curves"][0]["color"]).lower()

    for bad in (["axes"], ["fonts", "colours"], "colours", [1]):
        with pytest.raises(tg.RpcError, match="scope.*fonts.*breaks"):
            tg_app.call("graph.paste_format", graph=b.name, scopes=bad)
    with pytest.raises(tg.RpcError, match="'axes'"):
        b.paste_format(scopes="axes")
    for scopes in ("fonts", ["fonts"], ["frame", "scales"], "dimensions"):
        b.paste_format(scopes=scopes)
        assert color() == "#00ff00", scopes
    b.paste_format(scopes="colors")
    assert color() == "#ff0000"
    b.set_curve_style(0, color="#00ff00")
    b.paste_format()
    assert color() == "#ff0000"


def test_unknown_words_of_analysis_options_are_refused(tg_app: tg.Session) -> None:
    tg_app.call("app.new_project", force=True)
    x = [i * 0.25 for i in range(64)]
    y = [2.0 + (v - 8.0) ** 2 * 0.1 + (i % 3) * 0.2 for i, v in enumerate(x)]
    g = tg_app.plot_xy(x=x, y=[y, y])
    calls: List[Tuple[str, Dict[str, Any], str, List[Any]]] = [
        ("analysis.fit_nonlinear", {"model": "Gauss"}, "algorithm",
         ["", "lm", "LM", "lm_unscaled", "simplex", "nelder_mead"]),
        ("signal.envelope", {}, "method", ["", "hilbert", "Peak"]),
        ("signal.wavelet_denoise", {}, "wavelet", ["", "db4", "haar", "Haar"]),
        ("signal.fsd", {"gamma": 0.5}, "apodization", ["", "bessel", "Gaussian"]),
        ("graph.set_stack_offsets", {}, "mode", [0, 1, "0", "1", "uniform", "waterfall", "none", ""]),
    ]
    for method, base, key, good in calls:
        for word in good:
            tg_app.call(method, graph=g.name, **base, **{key: word})
        with pytest.raises(tg.RpcError, match="'zz' .expected"):
            tg_app.call(method, graph=g.name, **base, **{key: "zz"})
    with pytest.raises(tg.RpcError, match="mode"):
        g.set_stack_offsets(mode=7)


def test_fixed_parameters_of_a_fit_take_no_values(tg_app: tg.Session) -> None:
    """fixed={'a': 0.9} was read as "fixed at the estimated start value"."""
    tg_app.call("app.new_project", force=True)
    x = [float(i) for i in range(10)]
    t = tg_app.create_table({"x": x, "y": [1.0 + 2.0 * v for v in x]})
    kw: Dict[str, Any] = dict(
        formula="a+b*x", param_names=["a", "b"], table=t, x_col="x", y_col="y", plot_curve=False
    )
    for bad in ({"a": 0.9}, {"a": 0}, [0.9]):
        with pytest.raises(tg.RpcError, match="'fixed' takes"):
            tg_app.fit_nonlinear(fixed=bad, **kw)
    r = tg_app.fit_nonlinear(fixed={"a": True, "b": False}, init_params={"a": 0.9, "b": 1.0}, **kw)
    assert r["params"]["a"] == pytest.approx(0.9)
    assert r["params"]["b"] != pytest.approx(1.0)


def test_create_table_refuses_values_as_column_names(tg_app: tg.Session) -> None:
    for key in ("columns", "col_names"):
        with pytest.raises(TypeError, match="data="):
            tg_app.create_table(**{key: {"a": [1, 2]}})
    assert tg_app.create_table(columns=["a", "b"]).info()["cols"] == 2

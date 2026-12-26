"""Regression tests for the JSON-RPC server and the Python SDK transport / data coercion."""

from __future__ import annotations

import ast
import inspect
import re
import socket
import sys
import threading
import types
import warnings
from pathlib import Path
from typing import Any, Dict, List, Set, Tuple
from unittest import mock

import pytest

import torigraph as tg
from torigraph.client import _coerce_1d_sequence, _coerce_tabular_input, _TcpTransport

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

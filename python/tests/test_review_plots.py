"""Regression tests for plots, panel sharing and the command line of ToriGraph."""

from __future__ import annotations

import os
import subprocess
from pathlib import Path
from typing import Any, Dict, List, Tuple

import pytest

import torigraph as tg


def _axis(app: tg.Session, graph: str, axis: str, layer: int = 0) -> Tuple[float, float]:
    ax = app.call("graph.get_info", graph=graph)["layers"][layer]["axes"][axis]
    return ax["min"], ax["max"]


# --------------------------------------------------------------------------- polar style


def _polar(app: tg.Session, tmp_path: Path, tag: str, **kw: Any) -> Tuple[tg.GraphProxy, bytes]:
    tbl = app.create_table({"th": list(range(0, 360, 15)), "r": [2.0] * 12 + [1.0] * 12})
    g = app.plot_polar(tbl, 0, 1, **kw)
    out = tmp_path / f"{tag}.png"
    g.export(str(out), dpi=100)
    return g, out.read_bytes()


def test_plot_polar_style(tg_app: tg.Session, tmp_path: Path) -> None:
    default, default_png = _polar(tg_app, tmp_path, "default")
    _, line = _polar(tg_app, tmp_path, "line", style="line")
    scatter_graph, scatter = _polar(tg_app, tmp_path, "scatter", style="scatter")
    both_graph, both = _polar(tg_app, tmp_path, "both", style="line_symbol")
    assert default_png == line  # the default is the plain line
    assert len({line, scatter, both}) == 3
    assert "style='line'" in default.to_python()["code"]
    assert "style='scatter'" in scatter_graph.to_python()["code"]
    assert "style='line_symbol'" in both_graph.to_python()["code"]

    n = len(tg_app.call("app.list_windows")["windows"])
    for bad in ("no such style", "pie"):
        with pytest.raises(tg.ToriGraphError):
            tg_app.plot_polar(tg_app.create_table({"a": [1, 2], "b": [1, 2]}), 0, 1, style=bad)
        n += 1  # the table; no graph is left behind
        assert len(tg_app.call("app.list_windows")["windows"]) == n


# --------------------------------------------------------------------------- shared axes


def _panels(app: tg.Session, ys: List[List[float]], **kw: Any) -> List[tg.GraphProxy]:
    out = []
    for y in ys:
        tbl = app.create_table({"x": list(range(len(y))), "y": y})
        out.append(app.plot_xy(tbl, 0, 1, **kw))
    return out


def test_share_y_uses_one_range(tg_app: tg.Session) -> None:
    a, b = _panels(tg_app, [[0, 1, 2, 3, 4, 5], [0, 2, 4, 6, 8, 10]])
    m = tg_app.merge_graphs([a, b], cols=2)
    assert _axis(tg_app, m.name, "y", 0) != _axis(tg_app, m.name, "y", 1)
    res = m.arrange_layers(rows=1, cols=2, share_y=True)
    assert "warnings" not in res
    lo, hi = _axis(tg_app, m.name, "y", 0)
    assert (lo, hi) == _axis(tg_app, m.name, "y", 1)
    assert lo <= 0 and hi >= 10


def test_share_x_is_per_column(tg_app: tg.Session) -> None:
    ys = [[1.0] * 3 + [2.0], [1.0] * 9 + [2.0], [1.0] * 19 + [2.0], [1.0] * 39 + [2.0]]
    m = tg_app.merge_graphs(_panels(tg_app, ys), rows=2, cols=2)
    m.arrange_layers(rows=2, cols=2, share_x=True)
    xs = [_axis(tg_app, m.name, "x", i) for i in range(4)]
    assert xs[0] == xs[2] and xs[1] == xs[3] and xs[0] != xs[1]


def test_merge_hide_inner_axes_uses_one_range(tg_app: tg.Session) -> None:
    a, b = _panels(tg_app, [[0, 1, 2, 3, 4, 5], [0, 2, 4, 6, 8, 10]])
    res = tg_app.call("graph.merge_graphs", graphs=[a.name, b.name], cols=2, hide_inner_axes=True)
    assert _axis(tg_app, res["name"], "y", 0) == _axis(tg_app, res["name"], "y", 1)


def test_unlike_axes_are_not_shared(tg_app: tg.Session, tmp_path: Path) -> None:
    a, b = _panels(tg_app, [[1, 2, 3, 4, 5], [1, 10, 100, 1000, 10000]])
    b.set_axis("y", scale="log10")
    m = tg_app.merge_graphs([a, b], cols=2)
    before = [_axis(tg_app, m.name, "y", i) for i in range(2)]
    res = m.arrange_layers(rows=1, cols=2, share_y=True)
    assert [_axis(tg_app, m.name, "y", i) for i in range(2)] == before
    assert any("cannot share" in w for w in res["warnings"])


# --------------------------------------------------------------------------- page shape


@pytest.mark.parametrize("kind", ["polar", "ternary", "pole"])
def test_two_column_preset_keeps_circles_round(tg_app: tg.Session, tmp_path: Path, kind: str) -> None:
    if kind == "polar":
        g, _ = _polar(tg_app, tmp_path, "round")
    elif kind == "ternary":
        t = tg_app.create_table({"a": [20, 50, 30], "b": [30, 25, 30], "c": [50, 25, 40]})
        g = tg_app.plot_ternary(t, 0, 1, 2)
    else:
        rows = [(a, b, 1 + a * 0.01) for a in range(0, 91, 10) for b in range(0, 360, 10)]
        t = tg_app.create_table(dict(zip("abI", map(list, zip(*rows)))))
        g = tg_app.plot_pole_figure(t, "a", "b", "I")
    g.apply_style_preset("journal_2col_175mm")
    assert tg_app.call("graph.get_info", graph=g.name)["aspect_ratio"] == pytest.approx(1.0)


# --------------------------------------------------------------------------- bars, titles


def test_auto_layout_keeps_bars_on_zero(tg_app: tg.Session) -> None:
    t = tg_app.create_table(
        {
            "cat": ["AAAA", "BBBB", "CCCC"],
            "LongSeriesNameOne": [95.0, 98.0, 99.0],
            "LongSeriesNameTwo": [99.0, 97.0, 98.0],
        }
    )
    res = tg_app.call("plot.xy", table=t.name, x_col=0, y_cols=[1, 2], style="vertical_bars")
    g = tg_app.graph(res["name"])
    g.apply_style_preset("lab_slide_83mm")
    assert _axis(tg_app, g.name, "y")[0] == 0
    g.auto_layout()
    assert _axis(tg_app, g.name, "y")[0] == 0


def test_qq_title_names_the_column_not_a_unit(tg_app: tg.Session) -> None:
    t = tg_app.create_table({"A": [0.1, 0.5, -0.4, 1.2, -1.0]})
    res = tg_app.call("plot.qq", table=t.name, col=0)
    g = tg_app.graph(res["name"])
    g.apply_style_preset("isij_85mm")
    info: Dict[str, Any] = tg_app.call("graph.get_info", graph=g.name)
    title = info["layers"][0]["axes"]["y"]["title"]
    assert "Sample Quantiles" in title and "A" in title
    assert "/" not in title.replace("</", "")


def test_strain_rate_sample_uses_superscripts(tg_app: tg.Session) -> None:
    res = tg_app.load_sample_dataset("strain_rate_flow_stress")
    text = tg_app.call("graph.get_info", graph=res["graph"])["layers"][0]["legend_text"]
    assert "10<sup>-3</sup> s<sup>-1</sup>" in text
    assert "^" not in text


# --------------------------------------------------------------------------- 3D export and page fit

Image = pytest.importorskip("PIL.Image")



def test_fit_layers_to_page_refits_a_fixed_frame(tg_app: tg.Session, tmp_path: Path) -> None:
    def width(g: tg.GraphProxy) -> int:
        """Width of everything drawn on the page (px)."""
        g.export(str(tmp_path / "fit.png"), dpi=100)
        with Image.open(tmp_path / "fit.png") as im:
            box = im.convert("L").point(lambda v: 255 if v < 128 else 0).getbbox()
        return int(box[2] - box[0])

    for fit in (lambda g: g.fit_layers_to_page(), lambda g: g.arrange_layers(1, 1, fit=True)):
        g = tg_app.plot_xy(tg_app.create_table({"x": [1, 2, 3], "y": [1, 2, 3]}), 0, 1)
        g.apply_style_preset("isij_85mm")
        g.set_page_size(170, 170, "mm")
        before = width(g)
        fit(g)
        assert width(g) > 1.5 * before


# --------------------------------------------------------------------------- command line


def _run(exe: Path, *args: str) -> "subprocess.CompletedProcess[str]":
    env = dict(os.environ, TORIGRAPH_NO_OLE_REGISTER="1")
    return subprocess.run(
        [str(exe), "--headless", *args],
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )


@pytest.mark.parametrize("args", [["--lang=fr"], ["-l=zz"], ["--ui-style=foo"], ["--ui-style", "foo"]])
def test_invalid_option_value_exits_2(torigraph_exe: Path, tmp_path: Path, args: List[str]) -> None:
    script = tmp_path / "s.py"
    script.write_text("print('ran')\n", encoding="utf-8")
    res = _run(torigraph_exe, *args, "--run-python", str(script))
    assert res.returncode == 2
    assert args[-1].split("=")[-1] in res.stderr and "ran" not in res.stdout


def test_valid_option_values_and_missing_file(torigraph_exe: Path, tmp_path: Path) -> None:
    script = tmp_path / "s.py"
    script.write_text("import sys; print('ran', sys.argv[1:])\n", encoding="utf-8")
    # what follows the script belongs to the script
    res = _run(torigraph_exe, "--lang=en_US", "--ui-style=ribbon", "--run-python", str(script), "--lang=fr")
    assert res.returncode == 0 and "ran ['--lang=fr']" in res.stdout
    res = _run(torigraph_exe, str(tmp_path / "無い file.sciprj"), "--run-python", str(script))
    assert res.returncode == 0 and "無い file.sciprj" in res.stderr


def test_help_lists_the_existing_languages(torigraph_exe: Path) -> None:
    out = _run(torigraph_exe, "--help").stdout
    assert "'ja', 'en'" in out and "'fr'" not in out

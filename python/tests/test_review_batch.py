"""Regression tests for graph.batch_clone, titles of a style preset, and the SDK installer."""

from __future__ import annotations

import os
import shutil
import subprocess
import warnings
from pathlib import Path
from typing import Any, Dict, List, Tuple

import pytest

import torigraph as tg

REPO = Path(__file__).resolve().parents[2]
POWERSHELL = shutil.which("powershell")
X = [float(i) for i in range(1, 11)]


def _tables(app: tg.Session) -> Tuple[tg.TableProxy, tg.TableProxy]:
    app.call("app.new_project", force=True)
    a = {"x": X, "y": [2 * v + 1 + 0.1 * (-1) ** int(v) for v in X], "z": [v * v for v in X], "e": [1.0] * 10}
    b = {"x": X, "y": [20 - 1.5 * v for v in X], "z": [v**3 for v in X], "e": [2.0] * 10}
    return app.create_table(a, name="A"), app.create_table(b, name="B")


def _clone(graph: tg.GraphProxy, table: Any, **kwargs: Any) -> Tuple[List[str], str]:
    """Names of the new graphs and the text of all warnings."""
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        res = graph.batch_clone([table], **kwargs)
    assert res["ok"] is True
    return res["cloned_graphs"], "\n".join(str(w.message) for w in caught)


def _layer(app: tg.Session, graph: str, index: int = 0) -> Dict[str, Any]:
    return app.call("graph.get_info", graph=graph)["layers"][index]


def _curves(app: tg.Session, graph: str) -> List[str]:
    return [c["title"] for c in _layer(app, graph)["curves"]]


def _saved_graph(app: tg.Session, graph: str, path: Path) -> str:
    app.save_project(str(path))
    text = path.read_bytes().decode("utf-8", "replace")
    return next(p for p in text.split("<multiLayer>") if p.lstrip().startswith(graph + "\t"))


@pytest.mark.parametrize("analysis", ["linear", "robust", "smooth"])
def test_batch_clone_leaves_out_results_of_the_old_data(tg_app: tg.Session, tmp_path: Path, analysis: str) -> None:
    """The graph of B showed the fit line of A, and raw data of B as the smoothed curve."""
    a, b = _tables(tg_app)
    g = tg_app.plot_xy(a, "x", ["y", "z"], style="scatter", graph_name="Src")
    if analysis == "linear":
        tg_app.fit_linear(graph=g, curve=0, conf_band=True)
    elif analysis == "robust":
        tg_app.fit_robust(graph=g, curve=0)  # adds a text box with slope and intercept
    else:
        tg_app.smooth(graph=g, curve=0, method="savgol")
    before = _curves(tg_app, g.name)
    assert len(before) > 2

    (name,), message = _clone(g, b)
    assert _curves(tg_app, name) == ["B_y", "B_z"]
    assert before[2] in message and "calculated from the data of graph 'Src'" in message
    saved = _saved_graph(tg_app, name, tmp_path / "p.sciprj")
    assert "ConfBand" not in saved and "<text>" not in saved
    legend = next(line for line in saved.splitlines() if line.startswith("<legend>"))
    assert legend.count("\\c{") == 2
    assert _curves(tg_app, g.name) == before

    # On its own table the fit still belongs to the data.
    (name,), message = _clone(g, a)
    assert _curves(tg_app, name) == before and message == ""


def test_batch_clone_leaves_out_the_distribution_of_the_old_data(tg_app: tg.Session) -> None:
    a, b = _tables(tg_app)
    g = tg_app.plot_histogram(a, ["y"], overlay_pdf="normal")
    assert len(_curves(tg_app, g.name)) == 2
    (name,), message = _clone(g, b)
    assert _curves(tg_app, name) == ["B_y"] and "calculated from" in message


def test_batch_clone_keeps_functions_and_notes_of_the_user(tg_app: tg.Session, tmp_path: Path) -> None:
    a, b = _tables(tg_app)
    g = tg_app.plot_xy(a, "x", ["y"], style="scatter", graph_name="Src")
    tg_app.fit_linear(graph=g, curve=0)
    g.add_text("T = 25 \u00b1 2 K")
    tg_app.call("plot.function", graph=g.name, formula="2*x+1", x_min=1, x_max=10)
    curves = _curves(tg_app, g.name)
    (name,), _ = _clone(g, b)
    assert _curves(tg_app, name) == ["B_y", curves[-1]] and len(curves) == 3
    assert "T = 25" in _saved_graph(tg_app, name, tmp_path / "p.sciprj")


def test_batch_clone_leaves_out_what_has_no_column(tg_app: tg.Session) -> None:
    """The last column stood in: Y as its own error bars, and one Y column drawn twice."""
    a, _ = _tables(tg_app)
    no_err = tg_app.create_table({"x": X, "y": X}, name="NoErr")
    g = tg_app.plot_xy(a, "x", ["y"], y_err_cols=["e"], style="scatter")
    assert _curves(tg_app, g.name) == ["A_y", "A_e"]
    (name,), message = _clone(g, no_err)
    assert _curves(tg_app, name) == ["NoErr_y"] and "A_e" in message

    g = tg_app.plot_xy(a, "x", ["y", "z"])
    other = tg_app.create_table({"x": X, "z": X}, name="NoY")
    (name,), message = _clone(g, other)
    assert _curves(tg_app, name) == ["NoY_z"] and "A_y" in message

    short = tg_app.create_table({"p": [1.0, 2.0, 3.0], "q": [3.0, 2.0, 1.0]}, name="Short")
    (name,), message = _clone(g, short)
    assert _curves(tg_app, name) == ["Short_q"] and "A_z" in message

    # Other names in the same places are the same curves.
    same = tg_app.create_table({"t": X, "load": X, "disp": X, "err": X}, name="Same")
    g = tg_app.plot_xy(a, "x", ["y", "z"], y_err_cols=["e", None])
    (name,), message = _clone(g, same)
    assert sorted(_curves(tg_app, name)) == ["Same_disp", "Same_err", "Same_load"] and message == ""

    only_x = tg_app.create_table({"x": X}, name="OnlyX")
    names, message = _clone(g, only_x)
    assert names == [] and "OnlyX" in message
    with pytest.raises(tg.ToriGraphError, match="no column"):
        tg_app.call("graph.batch_clone", graph=g.name, table="OnlyX")


def test_batch_clone_draws_the_columns_asked_for(tg_app: tg.Session, tmp_path: Path) -> None:
    """x_col and y_cols changed the designations of the table and not the curves."""
    a, b = _tables(tg_app)

    def lines(graph: str) -> List[List[str]]:
        saved = _saved_graph(tg_app, graph, tmp_path / "p.sciprj")
        return [s.split("\t")[1:3] for s in saved.splitlines() if s.startswith("curve\t")]

    g = tg_app.plot_xy(a, "x", ["y"], y_err_cols=["e"])
    designations = [c["plot_designation"] for c in b.info()["columns"]]
    (name,), message = _clone(g, b, y_cols=["z"])
    assert lines(name) == [["B_x", "B_z"]]
    assert _curves(tg_app, name) == ["B_z"] and "A_e" in message  # e is the error of y
    (name,), _ = _clone(g, b, y_cols=["y"])
    assert _curves(tg_app, name) == ["B_y", "B_e"]
    (name,), _ = _clone(g, b, x_col="y", y_cols=["z"])
    assert lines(name) == [["B_y", "B_z"]]
    assert _layer(tg_app, name)["axes"]["x"]["title"] == "y"
    assert [c["plot_designation"] for c in b.info()["columns"]] == designations

    g = tg_app.plot_xy(a, "x", ["y", "z"])
    (name,), _ = _clone(g, b, y_cols=["z", "e"])
    assert lines(name) == [["B_x", "B_z"], ["B_x", "B_e"]]
    (name,), message = _clone(g, b, y_cols=["e"])
    assert lines(name) == [["B_x", "B_e"]] and "A_z" in message
    windows = len(tg_app.list_windows())
    with pytest.raises(tg.ToriGraphError):
        g.batch_clone([a, b], y_cols=["none"])
    assert len(tg_app.list_windows()) == windows


def test_batch_clone_names_the_new_column_on_the_right_axis(tg_app: tg.Session) -> None:
    a, _ = _tables(tg_app)
    c = tg_app.create_table({"time": X, "load": X, "disp": X}, name="C")
    g = tg_app.plot_double_y(a, "x", "y", "z")
    assert _layer(tg_app, g.name)["axes"]["right"]["title"] == "z"
    (name,), _ = _clone(g, c)
    axes = _layer(tg_app, name)["axes"]
    assert [axes[k]["title"] for k in ("x", "y", "right")] == ["time", "load", "disp"]

    g.set_axis("right", title="Typed")
    (name,), _ = _clone(g, c)
    assert _layer(tg_app, name)["axes"]["right"]["title"] == "Typed"


def test_preset_titles_stay_after_reopen_redo_and_new_curve(tg_app: tg.Session, tmp_path: Path) -> None:
    """'Strain / %' went back to the column name 'Strain (%)' whenever the titles were refreshed."""

    def titles(graph: str) -> List[str]:
        axes = _layer(tg_app, graph)["axes"]
        return [axes["x"]["title"], axes["y"]["title"]]

    tg_app.call("app.new_project", force=True)
    data = {"Strain (%)": X, "Stress (MPa)": X, "Size (grain)": X, "Q (MPa)": X}
    t = tg_app.create_table(data, name="T")
    g = tg_app.plot_xy(t, 0, [1], graph_name="G")
    assert titles("G") == ["Strain (%)", "Stress (MPa)"]
    plain = str(tmp_path / "plain.sciprj")
    tg_app.save_project(plain)

    g.apply_style_preset("isij_85mm")
    styled = ["Strain / %", "Stress / MPa"]
    assert titles("G") == styled
    tg_app.undo()
    assert titles("G") == ["Strain (%)", "Stress (MPa)"]
    tg_app.redo()
    assert titles("G") == styled

    path = tmp_path / "styled.sciprj"
    tg_app.save_project(str(path))
    tg_app.open_project(str(path))
    assert titles("G") == styled
    tg_app.graph("G").add_curve("T", 3, 0)
    assert titles("G")[0] == "Strain / %"

    # A file of 1.1.0 has the same titles but no attribute.
    text = path.read_bytes()
    assert text.count(b' slashNames="1"') == 1
    old = tmp_path / "old.sciprj"
    old.write_bytes(text.replace(b' slashNames="1"', b""))
    tg_app.open_project(str(old))
    assert titles("G") == styled

    # Without a preset the column name is shown as it is, also after reopening.
    tg_app.open_project(plain)
    assert titles("G") == ["Strain (%)", "Stress (MPa)"]
    g = tg_app.plot_xy("T", 0, [2], graph_name="H")
    g.apply_style_preset("isij_85mm")
    assert titles("H") == ["Strain / %", "Size (grain)"]


@pytest.mark.skipif(not POWERSHELL, reason="needs Windows PowerShell")
@pytest.mark.parametrize(
    "commands, found",
    [
        ({"py": "3 13"}, "py"),
        ({"python": "3 12"}, "python"),
        ({"py": "3 7", "python": "", "python3": "3 9"}, "python3"),
        ({"python": ""}, None),  # the stub that only opens the Store
    ],
)
def test_sdk_installer_finds_python_in_windowsapps(tmp_path: Path, commands: Dict[str, str], found: str) -> None:
    """py.exe and python.exe of the Python Install Manager and the Store were skipped by their path."""
    apps = tmp_path / "Microsoft" / "WindowsApps"
    apps.mkdir(parents=True)
    for name, version in commands.items():
        body = '@echo %PYTHON_MANAGER_AUTOMATIC_INSTALL%>>"%~dp0calls.txt"\n@echo note 1>&2\n'
        body += f"@echo {version}\n@exit /b 0\n" if version else "@exit /b 9009\n"
        (apps / f"{name}.cmd").write_text(body, "ascii")
    env = dict(os.environ, PATH=f"{apps};{os.environ['SystemRoot']}\\System32")
    cmd = [POWERSHELL, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File"]
    cmd += [str(REPO / "scripts" / "install-python-sdk.ps1"), "-SdkDir", str(tmp_path / "missing")]
    res = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=60)
    if found:
        assert f"{found}.cmd" in res.stdout and "not found on PATH" not in res.stdout, res.stdout + res.stderr
    else:
        assert "not found on PATH" in res.stdout, res.stdout + res.stderr
    # The question must not make the Install Manager download a Python.
    assert set((apps / "calls.txt").read_text("ascii").split()) == {"false"}

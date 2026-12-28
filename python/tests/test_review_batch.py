"""Regression tests for titles of a style preset, and the SDK installer."""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path
from typing import Any, Dict, List

import pytest

import torigraph as tg

REPO = Path(__file__).resolve().parents[2]
POWERSHELL = shutil.which("powershell")
X = [float(i) for i in range(1, 11)]


def _layer(app: tg.Session, graph: str, index: int = 0) -> Dict[str, Any]:
    return app.call("graph.get_info", graph=graph)["layers"][index]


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

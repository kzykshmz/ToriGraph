"""Regression tests for the installer scripts, the CMake presets and the command line help."""

from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[2]
SDK_PS1 = REPO / "scripts" / "install-python-sdk.ps1"
POWERSHELL = shutil.which("powershell")
needs_powershell = pytest.mark.skipif(not POWERSHELL, reason="needs Windows PowerShell")


def _fake_python(folder: Path, pip: str) -> Path:
    """py.cmd that answers as Python 3.11 and runs the batch line ``pip`` for ``-m pip``."""
    folder.mkdir()
    exe = folder / "py.cmd"
    lines = ["@echo off", 'echo %*| findstr /c:"sys.version_info" >nul && (echo 3 11& exit /b 0)']
    lines += ['echo %*>>"%~dp0calls.txt"', pip]
    exe.write_text("\n".join(lines) + "\n", "ascii")
    return exe


def _sdk(folder: Path, wheel: bool = True) -> Path:
    (folder / "wheels").mkdir(parents=True)
    if wheel:
        (folder / "wheels" / "torigraph-1.1.0-py3-none-any.whl").write_bytes(b"")
    return folder


def _path_env(*folders: Path) -> dict:
    path = [str(f) for f in folders] + [os.environ["SystemRoot"] + r"\System32"]
    return dict(os.environ, PATH=";".join(path))


def _install(env: dict, *args: str) -> subprocess.CompletedProcess:
    cmd = [POWERSHELL, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(SDK_PS1), *args]
    return subprocess.run(cmd, env=env, capture_output=True, text=True, errors="replace", timeout=60)


@needs_powershell
def test_sdk_installer_reports_a_failure(tmp_path):
    """The exit code was always 0, so the Start menu entry closed before the message could be read."""
    sdk = str(_sdk(tmp_path / "sdk [1]"))
    failing = _path_env(_fake_python(tmp_path / "bad", "exit /b 1").parent)
    working = _path_env(_fake_python(tmp_path / "good", "exit /b 0").parent)
    nothing = _path_env()
    for env, code in ((failing, 1), (nothing, 1), (working, 0)):
        res = _install(env, "-SdkDir", sdk)
        assert res.returncode == code, res.stdout + res.stderr
        # the installer itself goes on without the SDK
        assert _install(env, "-SdkDir", sdk, "-Silent").returncode == 0
        assert _install(env, "-Uninstall").returncode == 0
    assert _install(working, "-SdkDir", str(tmp_path / "missing")).returncode == 1


@needs_powershell
def test_start_menu_entry_waits_after_a_failure(tmp_path):
    """The command of installer/ToriGraph.iss itself: it must come to the line 'Press Enter to close'."""
    iss = (REPO / "installer" / "ToriGraph.iss").read_text("utf-8-sig")
    line = next(s for s in iss.splitlines() if "{cm:MenuInstallPySdk}" in s and "Parameters:" in s)
    params = re.search(r'Parameters: "((?:[^"]|"")*)"', line).group(1).replace('""', '"').replace("{{", "{")
    app = tmp_path / "app"
    (app / "scripts").mkdir(parents=True)
    shutil.copy(SDK_PS1, app / "scripts")
    _sdk(app / "python")
    for pip, waits in (("exit /b 1", True), ("exit /b 0", False)):
        env = _path_env(_fake_python(tmp_path / pip[-1], pip).parent)
        cmd = f'"{POWERSHELL}" {params.replace("{app}", str(app))}'
        cmd = cmd.replace("-NoProfile", "-NoProfile -NonInteractive")  # Read-Host fails instead of waiting
        res = subprocess.run(cmd, env=env, capture_output=True, text=True, errors="replace", timeout=60)
        assert ("Exit code 1" in res.stdout and "Read-Host" in res.stderr) is waits, res.stdout + res.stderr


@needs_powershell
@pytest.mark.parametrize("extra", [(), ("-Uninstall",), ("-Silent",)])
def test_sdk_installer_does_not_replace_the_named_python(tmp_path, extra):
    """A mistyped -PythonExe installed into (or removed the SDK from) the first Python on PATH."""
    other = _fake_python(tmp_path / "other", "exit /b 0").parent
    sdk = _sdk(tmp_path / "sdk")
    wrong = str(tmp_path / "venv typo" / "Scripts" / "python.exe")
    res = _install(_path_env(other), "-SdkDir", str(sdk), "-PythonExe", wrong, *extra)
    assert res.returncode == 1 and "Python was not found" in res.stderr, res.stdout + res.stderr
    assert not (other / "calls.txt").exists()

    exe = _fake_python(tmp_path / "venv [1]", "exit /b 0")
    res = _install(_path_env(other), "-SdkDir", str(sdk), "-PythonExe", str(exe), *extra)
    assert res.returncode == 0 and (exe.parent / "calls.txt").exists(), res.stdout + res.stderr
    assert not (other / "calls.txt").exists()

    res = _install(_path_env(other), "-SdkDir", str(sdk), "-PythonExe", "py", *extra)  # a command name
    assert res.returncode == 0 and (other / "calls.txt").exists(), res.stdout + res.stderr


@needs_powershell
def test_sdk_installer_builds_without_installed_build_tools(tmp_path):
    """A new virtual environment has no setuptools/wheel, which --no-build-isolation needs."""
    fails = 'echo %*| findstr /c:"--no-build-isolation" >nul && exit /b 1\nexit /b 0'
    exe = _fake_python(tmp_path / "venv", fails)
    res = _install(_path_env(), "-SdkDir", str(_sdk(tmp_path / "sdk", wheel=False)), "-PythonExe", str(exe))
    calls = (exe.parent / "calls.txt").read_text("mbcs").splitlines()
    assert res.returncode == 0 and len(calls) == 2, res.stdout + res.stderr
    assert "--user" not in calls[-1]


def test_uninstaller_removes_the_folder_of_the_updater():
    """The uninstaller named a folder that the program never uses, so update packages stayed."""
    main = (REPO / "scidavis" / "src" / "main.cpp").read_text("utf-8")
    org = re.search(r'setOrganizationName\("(\w+)"\)', main).group(1)
    app = re.search(r'setApplicationName\("(\w+)"\)', main).group(1)
    iss = (REPO / "installer" / "ToriGraph.iss").read_text("utf-8-sig")
    section = iss.split("[UninstallDelete]")[1].split("\n[")[0]
    names = re.findall(r'^Type: filesandordirs; Name: "\{localappdata\}\\([^"]+)"', section, re.M)
    assert names == [rf"{org}\{app}\UpdateStaging"]


def test_documented_cmake_presets_can_be_built():
    """INSTALL.md names the presets release, asan and debug; debug had no build preset."""
    presets = json.loads((REPO / "CMakePresets.json").read_text("utf-8"))
    configure = {p["name"]: p for p in presets["configurePresets"] if not p.get("hidden")}
    assert set(configure) == {p["configurePreset"] for p in presets["buildPresets"]}
    # .deps holds a release Qt only: windeployqt fails for a program with the debug runtime.
    assert configure["debug"]["cacheVariables"]["CMAKE_MSVC_RUNTIME_LIBRARY"] == "MultiThreadedDLL"


def test_help_of_window_and_console_name_the_same_options():
    """--ui-style was missing in the help that ToriGraph.exe --help shows in a window."""
    main = (REPO / "scidavis" / "src" / "main.cpp").read_text("utf-8")
    helps = [part.split("return 0;")[0] for part in main.split('QObject::tr("Valid options are")')[1:]]
    options = [re.findall(r'QStringLiteral\("(--?[a-z][\w-]*)', h) for h in helps]
    assert len(options) == 2 and options[0] == options[1] and "--ui-style" in options[0]
    window = (REPO / "libscidavis" / "src" / "ApplicationWindow.cpp").read_text("utf-8")
    assert '"--ui-style=' in window

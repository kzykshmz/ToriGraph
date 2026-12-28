"""Regression tests for the SDK installer."""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path
from typing import Dict

import pytest

REPO = Path(__file__).resolve().parents[2]
POWERSHELL = shutil.which("powershell")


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

"""Regression tests for the developer tooling."""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[2]


@pytest.mark.parametrize("rel", ["scripts/register-ole.ps1", "test/00/regression.sh"])
def test_lf_only_scripts_stay_lf_with_autocrlf(rel, tmp_path):
    """Git for Windows sets core.autocrlf=true: a checkout must not turn these files into CRLF."""
    if not (REPO / ".git").exists() or not shutil.which("git"):
        pytest.skip("not a git checkout")
    cmd = ["git", "-c", "core.autocrlf=true", "checkout-index", f"--prefix={tmp_path.as_posix()}/", "--", rel]
    subprocess.run(cmd, cwd=REPO, check=True, capture_output=True, timeout=60)
    assert b"\r\n" not in (tmp_path / rel).read_bytes()

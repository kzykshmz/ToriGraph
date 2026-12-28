"""Regression tests for the developer tooling: line endings, dev.ps1 and the suite lists."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

import torigraph as tg

REPO = Path(__file__).resolve().parents[2]
DEV_PS1 = REPO / "scripts" / "dev.ps1"
POWERSHELL = shutil.which("powershell")
VS_ROOTS = [
    Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"),
    *(Path(r"C:\Program Files\Microsoft Visual Studio\2022") / e for e in ("Community", "Professional", "Enterprise")),
]


def _run_dev(*args: str, env: dict | None = None, timeout: float = 120) -> subprocess.CompletedProcess:
    cmd = [POWERSHELL, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(DEV_PS1), *args]
    return subprocess.run(
        cmd, env=env, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=timeout
    )


@pytest.mark.parametrize("rel", ["scripts/register-ole.ps1", "test/00/regression.sh"])
def test_lf_only_scripts_stay_lf_with_autocrlf(rel, tmp_path):
    """Git for Windows sets core.autocrlf=true: a checkout must not turn these files into CRLF."""
    if not (REPO / ".git").exists() or not shutil.which("git"):
        pytest.skip("not a git checkout")
    cmd = ["git", "-c", "core.autocrlf=true", "checkout-index", f"--prefix={tmp_path.as_posix()}/", "--", rel]
    subprocess.run(cmd, cwd=REPO, check=True, capture_output=True, timeout=60)
    assert b"\r\n" not in (tmp_path / rel).read_bytes()


def _ids(text: str) -> list[int]:
    return [int(x) for x in re.findall(r"\d+", text)]


def test_clipboard_suite_lists_agree():
    src = REPO / "scidavis" / "src"
    cpp = re.search(r"kClipboardSuites\[\] = \{([^}]*)\}", (src / "ole_test.cpp").read_text("utf-8"))
    ps1 = re.search(r"\$serialClipboardSet = @\(([^)]*)\)", DEV_PS1.read_text("utf-8"))
    assert cpp and ps1
    ids = _ids(cpp.group(1))
    assert ids == _ids(ps1.group(1)), "ole_test.cpp and dev.ps1 name different clipboard suites"
    doc = (REPO / "docs" / "fast-debugging.md").read_text("utf-8")
    assert f"`{', '.join(map(str, ids))}`" in doc, "docs/fast-debugging.md names other clipboard suites"

    # Every suite with a file of its own that copies to or reads the system clipboard is listed.
    uses = re.compile(
        r"QApplication::clipboard\(\)|copyGraphForPowerPoint\(|copyAllLayers\(|w->(copyMarker|cutSelection)\("
    )
    for path in src.glob("ole_test_suites_*.cpp"):
        m = re.fullmatch(r"ole_test_suites_(\d+)", path.stem)
        if m and uses.search(path.read_text("utf-8-sig")):
            assert int(m.group(1)) in ids, f"{path.name} uses the clipboard but is not a clipboard suite"


@pytest.mark.skipif(not POWERSHELL, reason="needs Windows PowerShell")
def test_dev_ps1_rejects_unknown_preset():
    """-Preset debug used to configure a Release build without a word."""
    res = _run_dev("cache-stats", "-Preset", "debug")
    assert res.returncode != 0
    assert "Preset" in res.stdout + res.stderr


_FAKE_OLE_TEST = r"""
using System; using System.IO; using System.Threading;
class P {
  static int Main(string[] a) {
    if (a[0] == "--list-suites") {
      foreach (string s in "36 37 38 39 40 41 42 43 44 47 48 179".Split(' ')) Console.WriteLine("Suite " + s + ": fake");
      return 0;
    }
    int rc = 0; string failed = "";
    string[] ids = a[0] == "--legacy-only" ? new[] { "legacy" } : a[0].Substring(8).Split(',');
    foreach (string id in ids) {
      long t0 = DateTime.UtcNow.Ticks;
      Thread.Sleep(id == "36" || id == "39" || id == "42" ? 4000 : 50);
      File.WriteAllText(Path.Combine(Environment.GetEnvironmentVariable("FAKE_SUITE_LOG"), id), t0 + " " + DateTime.UtcNow.Ticks);
      if (id == "43") return -1073741819;  // a crash: no summary line
      if (id == "40" || id == "47") { Console.Error.WriteLine("fake failure of " + id); rc = 1; failed += "," + id; }
    }
    if (rc != 0) Console.Error.WriteLine("[SUMMARY] Failed suites: " + failed.Substring(1) + " (1 of " + ids.Length + " run)");
    return rc;
  }
}
"""


@pytest.mark.skipif(not POWERSHELL, reason="needs Windows PowerShell")
@pytest.mark.skipif(not any(p.exists() for p in VS_ROOTS), reason="dev.ps1 needs Visual Studio 2022")
def test_dev_ps1_parallel_uses_a_work_queue(tmp_path):
    """Long suites overlap instead of queueing in one bucket; the clipboard lane stays serial."""
    exe_dir = tmp_path / "build" / "scidavis"
    exe_dir.mkdir(parents=True)
    source = tmp_path / "fake.cs"
    source.write_text(_FAKE_OLE_TEST, "ascii")
    exe = exe_dir / "scidavis_ole_test.exe"
    make = f"Add-Type -Path '{source}' -OutputAssembly '{exe}' -OutputType ConsoleApplication"
    subprocess.run([POWERSHELL, "-NoProfile", "-Command", make], check=True, capture_output=True, timeout=60)
    # Times of an earlier run: the three long suites go first.
    times = tmp_path / "build" / "ole_suite_times.txt"
    times.write_text("".join(f"{i} {4000 if i in (36, 39, 42) else 50}\n" for i in range(36, 45)), "ascii")

    log = tmp_path / "log"
    log.mkdir()
    env = dict(os.environ, FAKE_SUITE_LOG=str(log))
    res = _run_dev("test", "-Parallel", "-NoBuild", "-Jobs", "4", "-BuildDir", str(tmp_path / "build"), env=env)
    out = res.stdout + res.stderr

    span = {p.name: tuple(map(int, p.read_text().split())) for p in log.iterdir()}
    assert set(span) == {"legacy", "179", "47", "48", *map(str, range(36, 45))}, out

    assert res.returncode != 0
    summary = re.search(r"^\[SUMMARY\] Failed suites \((\d+)\): (.*)$", res.stdout, re.M)
    assert summary, out
    assert summary.group(1) == "3" and sorted(summary.group(2).strip().split(", ")) == ["40", "43", "47"], out
    assert "fake failure of 40" in out

    serial = sorted(span[k] for k in ("legacy", "47", "48", "179"))
    assert all(a[1] <= b[0] for a, b in zip(serial, serial[1:])), serial

    long_ones = [span[k] for k in ("36", "39", "42")]
    assert max(s for s, _ in long_ones) < min(e for _, e in long_ones), "long suites waited for each other"
    others = [span[k][0] for k in ("37", "38", "40", "41", "43", "44")]
    assert max(s for s, _ in long_ones) < min(others), "the longest suites must start first"

    recorded = dict(ln.split() for ln in times.read_text("ascii").splitlines())
    assert int(recorded["36"]) >= 4000


def test_ole_test_refuses_an_unknown_option(torigraph_exe):
    """--help started all suites on the desktop and the clipboard of the user."""
    exe = torigraph_exe.with_name("scidavis_ole_test.exe")
    if not exe.is_file():
        pytest.skip("scidavis_ole_test.exe is not built")
    # --list-suites: a program that ignores the unknown option prints the list and ends
    for option in ("--help", "--no-such-option", "--suite=", "--suite"):
        res = subprocess.run([str(exe), "--list-suites", option], capture_output=True, timeout=60)
        assert res.returncode == 2, option
        assert b"--legacy-only" in res.stderr, option


def _python_stub(folder: Path) -> dict:
    """An environment whose ``python`` only writes its arguments and TORIGRAPH_EXE to calls.txt."""
    folder.mkdir()
    (folder / "python.cmd").write_text(
        f'@echo %*>>"{folder}\\calls.txt"\n@echo [%TORIGRAPH_EXE%]>>"{folder}\\calls.txt"\n@exit /b 0\n', "ascii"
    )
    env = {k: v for k, v in os.environ.items() if k.upper() not in ("TORIGRAPH_EXE", "PATH")}
    return dict(env, PATH=f"{folder};{os.environ['PATH']}")


@pytest.mark.skipif(not POWERSHELL, reason="needs Windows PowerShell")
def test_dev_ps1_py_test_needs_the_chosen_build(tmp_path):
    """Without ToriGraph.exe in -BuildDir the tests ran against any other installed ToriGraph."""
    env = _python_stub(tmp_path / "stub")
    calls = tmp_path / "stub" / "calls.txt"
    build = tmp_path / "build"
    res = _run_dev("py-test", "-BuildDir", str(build), env=env)
    assert res.returncode != 0 and not calls.exists(), res.stdout + res.stderr
    assert "not found" in res.stdout + res.stderr

    (build / "scidavis").mkdir(parents=True)
    exe = build / "scidavis" / "ToriGraph.exe"
    exe.write_bytes(b"")
    for flags, slow in (((), False), (("-Slow",), True)):
        res = _run_dev("py-test", "-BuildDir", str(build), *flags, env=env)
        assert res.returncode == 0, res.stdout + res.stderr
        args, used = calls.read_text("mbcs").splitlines()[-2:]
        assert used.strip().lower() == f"[{exe}]".lower()
        assert ("not slow" in args) is not slow


def test_dev_ps1_gate_runs_the_slow_tests():
    """The tests marked slow ran neither in CI nor in any command."""
    gate = re.search(r'^    "gate" \{(.*?)^    \}', DEV_PS1.read_text("utf-8"), re.M | re.S)
    assert gate and re.search(r"py-test .*-Slow", gate.group(1))


@pytest.mark.skipif(not POWERSHELL, reason="needs Windows PowerShell")
@pytest.mark.parametrize(
    "wheels, newest", [(("1.9.0", "1.10.0", "1.1.0"), "1.10.0"), (("1.10.0", "1.10.2", "1.2.0.dev1"), "1.10.2")]
)
def test_sdk_installer_takes_the_newest_wheel(tmp_path, wheels, newest):
    """The wheels were compared as text: 1.9.0 was taken instead of 1.10.0."""
    env = _python_stub(tmp_path / "stub")
    (tmp_path / "sdk" / "wheels").mkdir(parents=True)
    for version in wheels:
        (tmp_path / "sdk" / "wheels" / f"torigraph-{version}-py3-none-any.whl").write_bytes(b"")
    cmd = [POWERSHELL, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File"]
    cmd += [str(REPO / "scripts" / "install-python-sdk.ps1"), "-SdkDir", str(tmp_path / "sdk")]
    cmd += ["-PythonExe", str(tmp_path / "stub" / "python.cmd")]
    subprocess.run(cmd, env=env, check=True, capture_output=True, timeout=60)
    calls = (tmp_path / "stub" / "calls.txt").read_text("mbcs")
    assert re.findall(r"torigraph-(.*?)-py3", calls) == [newest]


def test_graph_query_gadget_sends_known_parameters_only():
    """GraphProxy.query_gadget('delta_cursor') warned that its own parameter 'type' was ignored."""

    class _Session:
        def call(self, method, **params):
            return method, params

    graph = tg.GraphProxy(_Session(), "Graph1")
    assert graph.query_gadget("delta_cursor", create_table=True) == (
        "gadget.query",
        {"graph": "Graph1", "create_table": True},
    )

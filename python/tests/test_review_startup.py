"""Review regressions: start-up from the command line, files and scripts given there."""

from __future__ import annotations

import gzip
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any, List

import pytest

import torigraph as tg

pytestmark = pytest.mark.app


def _env(**extra: str) -> "dict[str, str]":
    env = dict(os.environ, TORIGRAPH_NO_OLE_REGISTER="1", TORIGRAPH_PYTHON_EXECUTABLE=sys.executable)
    env.update(extra)
    return env


def _run(exe: Path, *args: Any, **kw: Any) -> "subprocess.CompletedProcess[bytes]":
    kw.setdefault("env", _env())
    if "input" not in kw:
        kw.setdefault("stdin", subprocess.DEVNULL)
    return subprocess.run(
        [str(exe), "--headless", *map(str, args)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=60,
        **kw,
    )


def _script(folder: Path, text: str) -> Path:
    path = folder / "script.py"
    path.write_text(text, encoding="utf-8")
    return path


# R11-automation-1: the script ran on the empty start-up project and ToriGraph returned 0
def test_a_file_that_cannot_be_opened_ends_the_start(torigraph_exe: Path, tg_app: tg.Session, tmp_path: Path) -> None:
    good = tmp_path / "良い.sciprj"
    tg_app.create_table({"x": [1, 2, 3]}, name="StartUp")
    tg_app.save_project(str(good))
    data = good.read_bytes()
    bad = {
        "半分.sciprj": data[: len(data) // 2],
        "empty.sciprj": b"",
        "half.sciprj.gz": gzip.compress(data)[:300],
        "x.xlsx": b"PKxx",
        "x.opju": b"CPYU",
        "bin.csv": b"\0\xff" * 200,
    }
    script = _script(
        tmp_path,
        "import torigraph as tg\nprint('ran', [w['name'] for w in tg.connect().list_windows()])\n",
    )
    for name, content in bad.items():
        (tmp_path / name).write_bytes(content)
    names = [*bad, "missing.sciprj"]
    with ThreadPoolExecutor(3) as pool:
        results = pool.map(lambda name: _run(torigraph_exe, tmp_path / name, "--run-python", script), names)
    failures: List[str] = []
    for name, res in zip(names, results):
        if res.returncode != 2 or b"ran" in res.stdout or name not in res.stderr.decode("utf-8"):
            failures.append(f"{name}: {res.returncode} {res.stdout!r} {res.stderr!r}")
    assert not failures
    res = _run(torigraph_exe, good, "--run-python", script)
    assert res.returncode == 0 and b"StartUp" in res.stdout and not res.stderr


def test_launch_reports_a_file_that_is_not_there(torigraph_exe: Path) -> None:
    with pytest.raises(tg.ToriGraphError, match="not there.sciprj"):
        tg.launch(exe_path=torigraph_exe, timeout=60, extra_args=["not there.sciprj"]).close()


def test_unknown_option_without_a_window_exits_2(torigraph_exe: Path, tmp_path: Path) -> None:
    script = _script(tmp_path, "print('ran')\n")
    res = _run(torigraph_exe, "--rpc-prot=1", "--run-python", script)
    assert res.returncode == 2 and b"--rpc-prot=1" in res.stderr and b"ran" not in res.stdout


# R11-automation-2: both servers "listened", and all clients reached the first one
def test_pipe_name_in_use_exits_2(torigraph_exe: Path) -> None:
    name = f"tg_startup_{os.getpid()}"
    first = subprocess.Popen(
        [str(torigraph_exe), "--headless", "--rpc-pipe", name],
        env=_env(),
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
    )
    try:
        assert first.stdout is not None and name.encode() in first.stdout.readline()
        second = subprocess.Popen(
            [str(torigraph_exe), "--headless", "--rpc-pipe", name],
            env=_env(),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        try:
            _, err = second.communicate(timeout=30)
            assert second.returncode == 2 and name.encode() in err
        finally:
            second.kill()
            second.wait()
        with tg.connect(f"pipe://{name}", timeout=30) as app:
            assert app.ping()["pid"] == first.pid
    finally:
        first.kill()
        first.wait()


# R11-automation-3: input() waited for ever
def test_input_of_a_script_reads_what_torigraph_was_given(torigraph_exe: Path, tmp_path: Path) -> None:
    script = _script(tmp_path, "print('got', input())\n")
    res = _run(torigraph_exe, "--run-python", script, input=b"yes\n")
    assert res.returncode == 0 and b"got yes" in res.stdout
    res = _run(torigraph_exe, "--run-python", script)
    assert res.returncode == 1 and b"EOFError" in res.stderr


# R11-automation-4: nothing was said when Python could not be started
def test_missing_python_is_reported(torigraph_exe: Path, tmp_path: Path) -> None:
    script = _script(tmp_path, "print('ran')\n")
    env = _env(TORIGRAPH_PYTHON_EXECUTABLE=str(tmp_path / "none" / "python.exe"))
    res = _run(torigraph_exe, "--run-python", script, env=env)
    assert res.returncode == 1 and b"Failed to start Python" in res.stderr


@pytest.mark.skipif(os.environ.get("TORIGRAPH_SMOKE_NO_GUI") == "1", reason="opens a window (TORIGRAPH_SMOKE_NO_GUI)")
def test_missing_python_is_reported_in_the_window(torigraph_exe: Path, tmp_path: Path) -> None:
    script = _script(tmp_path, "print('ran')\n")
    log = tmp_path / "err.txt"
    with open(log, "wb") as err:
        proc = subprocess.Popen(
            [str(torigraph_exe), "--run-python", str(script)],
            env=_env(TORIGRAPH_PYTHON_EXECUTABLE=str(tmp_path / "none" / "python.exe")),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=err,
        )
    try:
        deadline = time.monotonic() + 40
        while not log.stat().st_size and time.monotonic() < deadline:
            assert proc.poll() is None
            time.sleep(0.1)
        time.sleep(0.2)
        assert script.as_posix() in log.read_text("utf-8", "replace")
    finally:
        proc.kill()
        proc.wait()


# R11-automation-5: "\r\n" of the script became "\r\r\n"
def test_output_of_a_script_is_passed_on_unchanged(torigraph_exe: Path, tmp_path: Path) -> None:
    script = _script(tmp_path, "import sys\nprint('name,value')\nprint('n,2')\nprint('出力', file=sys.stderr)\n")
    res = _run(torigraph_exe, "--run-python", script)
    eol = os.linesep.encode()
    assert res.stdout.endswith(b"name,value" + eol + b"n,2" + eol)
    assert res.stderr == "出力".encode() + eol
    assert res.stdout.startswith(b"TORIGRAPH_RPC_ENDPOINT=pipe://")
    assert res.stdout.splitlines()[1] == b"name,value"

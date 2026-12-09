"""Start-up smoke test of the real ToriGraph executable.

The C++ regression suites (``scidavis_ole_test.exe``) build GUI parts directly and never
run ``ToriGraph.exe``'s own start-up (``main.cpp``, settings, crash handler, RPC server,
first ``ApplicationWindow``).  A crash there went unnoticed once; these tests start the
real program and check, within a few seconds per launch:

1. the automation endpoint file (``--rpc-port-file``) is written,
2. a built-in sample opens and a PNG export of its graph has content,
3. the program ends by itself with exit code 0.

Launch modes:

* ``--headless --run-python <waiter>``: the waiter script returns when the test creates a
  flag file; ToriGraph then leaves its event loop and returns the script's exit code.  This
  is the only clean way to end a headless process (there is no "quit" RPC).
* visible window (no ``--headless``): the project is saved, then ``WM_CLOSE`` is posted to
  the main window, exactly as when a user closes it.  Opt out with ``TORIGRAPH_SMOKE_NO_GUI=1``.
* ``tg.launch(headless=True)``: the SDK path used by every ``app`` test.

On failure the message carries the exit code in hex (with the NTSTATUS name), the tail of
stderr/stdout and the crash-dump folder (``TORIGRAPH_CRASH_DUMP_DIR`` points to the test's
temporary folder).  Settings go to a temporary ini (``TORIGRAPH_SETTINGS_INI``) so the
user's registry is neither read nor written, and ``TORIGRAPH_NO_OLE_REGISTER=1`` is kept.

``scripts/dev.ps1 smoke`` runs this file against ``build/scidavis/ToriGraph.exe``.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional

import pytest

import torigraph as tg
from torigraph.client import _discover_torigraph_executable, _read_local_tcp_token_file

pytestmark = [pytest.mark.app, pytest.mark.smoke]

SMOKE_SAMPLE = "tensile_alznmg"
STARTUP_TIMEOUT = float(os.environ.get("TORIGRAPH_SMOKE_STARTUP_TIMEOUT", "90"))
EXIT_TIMEOUT = float(os.environ.get("TORIGRAPH_SMOKE_EXIT_TIMEOUT", "30"))
SMOKE_DPI = 96

# Exit codes worth naming when ToriGraph dies (NTSTATUS values seen as process exit codes).
_NTSTATUS_NAMES: Dict[int, str] = {
    0xC0000005: "STATUS_ACCESS_VIOLATION",
    0xC0000374: "STATUS_HEAP_CORRUPTION",
    0xC0000409: "STATUS_STACK_BUFFER_OVERRUN (fail-fast / __fastfail)",
    0xC00000FD: "STATUS_STACK_OVERFLOW",
    0xC0000135: "STATUS_DLL_NOT_FOUND",
    0xC0000139: "STATUS_ENTRYPOINT_NOT_FOUND",
    0xC0000142: "STATUS_DLL_INIT_FAILED",
    0xC000001D: "STATUS_ILLEGAL_INSTRUCTION",
    0xC0000094: "STATUS_INTEGER_DIVIDE_BY_ZERO",
    0xC0000602: "STATUS_FAIL_FAST_EXCEPTION",
    0xC000013A: "STATUS_CONTROL_C_EXIT",
    0x40010004: "DBG_TERMINATE_PROCESS",
    0x80000003: "STATUS_BREAKPOINT",
}

_WAITER_SCRIPT = """\
import os, sys, time
flag = sys.argv[1]
deadline = time.monotonic() + float(sys.argv[2])
while not os.path.exists(flag) and time.monotonic() < deadline:
    time.sleep(0.05)
sys.exit(0 if os.path.exists(flag) else 3)
"""


def describe_exit_code(rc: Optional[int]) -> str:
    """``-1073740940`` -> ``0xC0000374 (STATUS_HEAP_CORRUPTION, -1073740940)``."""
    if rc is None:
        return "still running"
    code = rc & 0xFFFFFFFF
    name = _NTSTATUS_NAMES.get(code)
    text = f"0x{code:08X}"
    if name:
        text += f" ({name}, {rc})"
    elif code != rc or code > 0xFFFF:
        text += f" ({rc})"
    return text


def _tail(path: Path, lines: int = 40, max_chars: int = 4000) -> str:
    try:
        text = path.read_bytes().decode("utf-8", errors="replace")
    except OSError:
        return "(unreadable)"
    text = "\n".join(text.rstrip().splitlines()[-lines:])
    if len(text) > max_chars:
        text = "..." + text[-max_chars:]
    return text or "(empty)"


def _find_deps_root(exe: Path) -> Optional[Path]:
    for anc in exe.parents:
        cand = anc / ".deps" / "Library"
        if cand.is_dir():
            return cand
    return None


def build_app_env(exe: Path, workdir: Path) -> Dict[str, str]:
    """Environment for a test launch; mirrors ``Set-QtRuntimeEnv`` in ``scripts/dev.ps1``."""
    env = dict(os.environ)
    for key in (
        "TORIGRAPH_DISABLE_CRASH_DUMP",
        "TORIGRAPH_CRASH_SELFTEST",  # left set in a shell it would crash every launch
        "TORIGRAPH_RPC_ENDPOINT",
        "TORIGRAPH_RPC_TOKEN",
    ):
        env.pop(key, None)
    path_entries: List[str] = [os.fspath(exe.parent)]
    deps = _find_deps_root(exe)
    if deps is not None:
        path_entries.append(os.fspath(deps / "bin"))
        platforms = deps / "plugins" / "platforms"
        if platforms.is_dir():
            env.setdefault("QT_QPA_PLATFORM_PLUGIN_PATH", os.fspath(platforms))
        sw_gl = deps / "bin" / "opengl32sw.dll"
        if sw_gl.is_file():
            env.setdefault("QT_OPENGL_DLL", os.fspath(sw_gl))
    env.setdefault("QT_OPENGL", "software")
    env["PATH"] = os.pathsep.join(path_entries + [env.get("PATH", "")])
    env["TORIGRAPH_NO_OLE_REGISTER"] = "1"
    env["TORIGRAPH_CRASH_DUMP_DIR"] = os.fspath(workdir / "crash-dumps")
    env["TORIGRAPH_SETTINGS_INI"] = os.fspath(workdir / "settings.ini")
    env["TORIGRAPH_PYTHON_EXECUTABLE"] = sys.executable
    return env


def _suppress_crash_dialogs() -> None:
    """Keep Windows Error Reporting from parking a crashed child behind a modal dialog."""
    if sys.platform != "win32":
        return
    import ctypes

    sem_failcriticalerrors, sem_nogpfaulterrorbox = 0x0001, 0x0002
    kernel32 = ctypes.windll.kernel32
    kernel32.SetErrorMode(kernel32.GetErrorMode() | sem_failcriticalerrors | sem_nogpfaulterrorbox)


def _list_dumps(dump_dir: Path) -> List[Path]:
    if not dump_dir.is_dir():
        return []
    return sorted(dump_dir.glob("*.dmp"))


def crash_report(
    headline: str,
    *,
    rc: Optional[int],
    dump_dir: Path,
    stderr_log: Optional[Path] = None,
    stdout_log: Optional[Path] = None,
    stderr_text: Optional[str] = None,
    cmd: Optional[List[str]] = None,
    elapsed: Optional[float] = None,
) -> str:
    """Multi-line failure text: exit code (hex), stderr tail and crash-dump location."""
    out = [headline]
    if cmd:
        out.append("command: " + subprocess.list2cmdline(cmd))
    out.append("exit code: " + describe_exit_code(rc))
    if elapsed is not None:
        out.append(f"elapsed: {elapsed:.1f}s")
    dumps = _list_dumps(dump_dir)
    out.append(f"crash dump folder: {dump_dir}")
    if dumps:
        out.extend(f"  dump: {d} ({d.stat().st_size} bytes)" for d in dumps)
        if any(d.stat().st_size == 0 for d in dumps):
            out.append("  (a 0-byte dump: the heap was too damaged for MiniDumpWriteDump)")
    else:
        out.append(
            "  (no .dmp written; heap corruption ends the process by fail-fast, which can "
            "bypass ToriGraph's unhandled-exception filter)"
        )
    if stderr_log is not None:
        out.append(f"--- stderr tail ({stderr_log}) ---")
        out.append(_tail(stderr_log))
    elif stderr_text is not None:
        out.append("--- stderr tail ---")
        out.append("\n".join(stderr_text.rstrip().splitlines()[-40:]) or "(empty)")
    if stdout_log is not None:
        out.append(f"--- stdout tail ({stdout_log}) ---")
        out.append(_tail(stdout_log, lines=15))
    return "\n".join(out)


@dataclass
class LaunchedApp:
    exe: Path
    workdir: Path
    cmd: List[str]
    proc: subprocess.Popen
    port_file: Path
    stdout_log: Path
    stderr_log: Path
    started: float = field(default_factory=time.monotonic)

    @property
    def dump_dir(self) -> Path:
        return self.workdir / "crash-dumps"

    def report(self, headline: str) -> str:
        return crash_report(
            headline,
            rc=self.proc.poll(),
            dump_dir=self.dump_dir,
            stderr_log=self.stderr_log,
            stdout_log=self.stdout_log,
            cmd=self.cmd,
            elapsed=time.monotonic() - self.started,
        )

    def wait_for_endpoint(self, timeout: float = STARTUP_TIMEOUT) -> str:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if self.port_file.is_file():
                try:
                    text = self.port_file.read_text(encoding="utf-8").strip()
                except OSError:
                    text = ""
                if text:
                    return text.splitlines()[0].strip()
            if self.proc.poll() is not None:
                pytest.fail(self.report("ToriGraph exited before writing the RPC port file"))
            time.sleep(0.05)
        pytest.fail(self.report(f"No RPC port file within {timeout:.0f}s ({self.port_file})"))

    def connect(self, endpoint: str) -> tg.Session:
        token = None
        bare = endpoint.split("?", 1)[0]
        if bare.startswith("tcp://"):
            port = bare.rsplit(":", 1)[-1]
            if port.isdigit():
                token = _read_local_tcp_token_file(int(port))
        try:
            return tg.connect(endpoint, token=token, timeout=30.0, check_version=False)
        except Exception as exc:  # noqa: BLE001 - surface it with the crash report
            pytest.fail(self.report(f"Could not connect to {endpoint}: {exc!r}"))

    def wait_exit(self, timeout: float = EXIT_TIMEOUT) -> int:
        try:
            return self.proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            pytest.fail(self.report(f"ToriGraph did not exit within {timeout:.0f}s"))

    def kill(self) -> None:
        if self.proc.poll() is None:
            self.proc.kill()
            try:
                self.proc.wait(timeout=5.0)
            except subprocess.TimeoutExpired:
                pass


def start_app(exe: Path, workdir: Path, *, headless: bool, extra_args: List[str]) -> LaunchedApp:
    workdir.mkdir(parents=True, exist_ok=True)
    port_file = workdir / "rpc_port.txt"
    stdout_log = workdir / "stdout.log"
    stderr_log = workdir / "stderr.log"
    cmd = [os.fspath(exe)]
    if headless:
        cmd.append("--headless")
    cmd += ["--rpc-port", "0", "--rpc-port-file", os.fspath(port_file)]
    cmd += extra_args
    _suppress_crash_dialogs()
    with open(stdout_log, "wb") as out, open(stderr_log, "wb") as err:
        proc = subprocess.Popen(
            cmd,
            stdin=subprocess.DEVNULL,
            stdout=out,
            stderr=err,
            cwd=os.fspath(exe.parent),
            env=build_app_env(exe, workdir),
        )
    return LaunchedApp(exe, workdir, cmd, proc, port_file, stdout_log, stderr_log)


def exercise_session(session: tg.Session, out_dir: Path, report) -> Path:
    """Open one sample and export its graph; ``report(msg)`` adds crash diagnostics."""
    try:
        info = session.info()
        assert info.get("name") == "ToriGraph", f"unexpected app.info: {info!r}"
        samples = [d.get("id") for d in session.list_sample_datasets()]
        assert samples, "app.list_sample_datasets returned nothing"
        sample = SMOKE_SAMPLE if SMOKE_SAMPLE in samples else samples[0]
        res = session.load_sample_dataset(sample, auto_plot=True)
        assert res.get("graph"), f"load_sample_dataset({sample!r}) made no graph: {res!r}"
        png = out_dir / f"smoke_{sample}.png"
        session.graph(res["graph"]).export(png, dpi=SMOKE_DPI)
    except Exception as exc:  # noqa: BLE001 - RPC errors, lost connection, asserts above
        pytest.fail(report(f"Session work failed: {exc!r}"))
    assert png.is_file(), f"PNG export missing: {png}"
    data = png.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"not a PNG file: {png}"
    assert len(data) > 2000, f"PNG export suspiciously small ({len(data)} bytes): {png}"
    try:
        from PIL import Image
    except ImportError:
        return png
    with Image.open(png) as raw_img:
        if raw_img.mode in ("RGBA", "LA") or (
            raw_img.mode == "P" and "transparency" in raw_img.info
        ):
            rgba = raw_img.convert("RGBA")
            bg = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
            img = Image.alpha_composite(bg, rgba).convert("RGB")
        else:
            img = raw_img.convert("RGB")
        gray = img.convert("L")
        lo, hi = gray.getextrema()
        assert img.width >= 200 and img.height >= 150, f"PNG too small: {img.size}"
        assert hi - lo > 100, f"PNG looks blank (gray range {lo}..{hi}): {png}"
        dark = sum(gray.histogram()[:200])
        assert dark / float(img.width * img.height) > 0.002, f"PNG has almost no ink: {png}"
    return png


@pytest.fixture(scope="module")
def smoke_exe() -> Path:
    try:
        return _discover_torigraph_executable()
    except tg.ToriGraphError as exc:
        if os.environ.get("TORIGRAPH_SMOKE_REQUIRE_EXE", "").strip() == "1":
            pytest.fail(f"ToriGraph executable required for the smoke test: {exc}")
        pytest.skip(f"ToriGraph executable not found (build it or set TORIGRAPH_EXE): {exc}")


def _post_close_to_windows(pid: int) -> List[str]:
    """Post WM_CLOSE to every visible top-level window of ``pid``; return their titles."""
    import ctypes
    from ctypes import wintypes

    user32 = ctypes.windll.user32
    found: List[tuple] = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def _enum(hwnd, _lparam):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            buf = ctypes.create_unicode_buffer(512)
            user32.GetWindowTextW(hwnd, buf, 512)
            found.append((hwnd, buf.value))
        return True

    user32.EnumWindows(_enum, 0)
    wm_close = 0x0010
    for hwnd, _title in found:
        user32.PostMessageW(hwnd, wm_close, 0, 0)
    return [t for _h, t in found]


def test_headless_start_export_and_clean_exit(smoke_exe: Path, tmp_path: Path) -> None:
    waiter = tmp_path / "waiter.py"
    waiter.write_text(_WAITER_SCRIPT, encoding="utf-8")
    flag = tmp_path / "done.flag"
    app = start_app(
        smoke_exe,
        tmp_path / "run",
        headless=True,
        extra_args=["--run-python", os.fspath(waiter), os.fspath(flag), str(STARTUP_TIMEOUT * 3)],
    )
    try:
        endpoint = app.wait_for_endpoint()
        session = app.connect(endpoint)
        try:
            exercise_session(session, tmp_path, app.report)
        finally:
            session.close()
        flag.write_text("done", encoding="utf-8")
        rc = app.wait_exit()
        assert rc == 0, app.report("Headless ToriGraph did not exit cleanly")
        assert not _list_dumps(app.dump_dir), app.report("A crash dump was written")
    finally:
        app.kill()


@pytest.mark.gui
@pytest.mark.skipif(sys.platform != "win32", reason="window close via WM_CLOSE is Windows-only")
def test_visible_window_start_export_and_close(smoke_exe: Path, tmp_path: Path) -> None:
    if os.environ.get("TORIGRAPH_SMOKE_NO_GUI", "").strip() == "1":
        pytest.skip("TORIGRAPH_SMOKE_NO_GUI=1: visible-window launch disabled")
    app = start_app(smoke_exe, tmp_path / "run", headless=False, extra_args=[])
    try:
        endpoint = app.wait_for_endpoint()
        session = app.connect(endpoint)
        try:
            exercise_session(session, tmp_path, app.report)
            # A saved project closes without the "Save changes?" question.
            session.save_project(tmp_path / "smoke_project.sciprj")
        finally:
            session.close()
        titles: List[str] = []
        deadline = time.monotonic() + 10.0
        while not titles and time.monotonic() < deadline and app.proc.poll() is None:
            titles = _post_close_to_windows(app.proc.pid)
            if not titles:
                time.sleep(0.1)
        assert titles or app.proc.poll() is not None, app.report("No visible ToriGraph window found")
        rc = app.wait_exit()
        assert rc == 0, app.report(f"ToriGraph did not exit cleanly after closing {titles!r}")
        assert not _list_dumps(app.dump_dir), app.report("A crash dump was written")
    finally:
        app.kill()


def minidump_exception_code(dump: Path) -> Optional[int]:
    """ExceptionCode of a minidump's exception stream (type 6), or None when it has none."""
    import struct

    data = dump.read_bytes()
    if data[:4] != b"MDMP":
        return None
    n_streams, dir_rva = struct.unpack_from("<II", data, 8)
    for i in range(n_streams):
        stream_type, _size, rva = struct.unpack_from("<III", data, dir_rva + 12 * i)
        if stream_type == 6:  # ExceptionStream: ThreadId, alignment, MINIDUMP_EXCEPTION
            return struct.unpack_from("<I", data, rva + 8)[0]
    return None


# What each self-test must leave in its dump: the real exception, not the abort() that the CRT
# raises afterwards for an uncaught C++ exception (CrashHandler.cpp kAbortCode = 0xE0544701).
_SELFTEST_EXCEPTION_CODES = {
    "seh": 0xC0000005,  # STATUS_ACCESS_VIOLATION
    "cxx": 0xE06D7363,  # MSVC C++ exception
    "abort": 0xE0544701,
    "stack": 0xC00000FD,  # STATUS_STACK_OVERFLOW: written on the overflowed thread's guarantee
}


@pytest.mark.skipif(sys.platform != "win32", reason="MiniDump crash handler is Windows-only")
@pytest.mark.parametrize("mode", sorted(_SELFTEST_EXCEPTION_CODES))
def test_crash_selftest_writes_one_dump(smoke_exe: Path, tmp_path: Path, mode: str) -> None:
    """``TORIGRAPH_CRASH_SELFTEST`` crashes ToriGraph on purpose right after the crash handler
    is installed: an access violation, an uncaught C++ exception and ``abort()`` (the path of
    ``qFatal``) must each leave exactly one non-empty dump. The C++ exception goes through the
    unhandled exception filter and then the CRT's terminate() -> abort(); a second dump with
    the same file name used to overwrite the first one, which holds the real exception."""
    workdir = tmp_path / "run"
    workdir.mkdir(parents=True, exist_ok=True)
    env = build_app_env(smoke_exe, workdir)
    env["TORIGRAPH_CRASH_SELFTEST"] = mode
    dump_dir = workdir / "crash-dumps"
    cmd = [os.fspath(smoke_exe), "--headless"]
    _suppress_crash_dialogs()
    t0 = time.monotonic()
    proc = subprocess.run(
        cmd,
        stdin=subprocess.DEVNULL,
        capture_output=True,
        cwd=os.fspath(smoke_exe.parent),
        env=env,
        timeout=STARTUP_TIMEOUT,
    )
    report = crash_report(
        f"crash self-test {mode!r}",
        rc=proc.returncode,
        dump_dir=dump_dir,
        stderr_text=proc.stderr.decode("utf-8", errors="replace"),
        cmd=cmd,
        elapsed=time.monotonic() - t0,
    )
    assert proc.returncode != 0, report
    dumps = _list_dumps(dump_dir)
    assert len(dumps) == 1, report
    assert dumps[0].stat().st_size > 0, report
    code = minidump_exception_code(dumps[0])
    want = _SELFTEST_EXCEPTION_CODES[mode]
    got = "none" if code is None else f"0x{code:08X}"
    assert code == want, report + f"\nexception code in dump: {got} (want 0x{want:08X})"


def test_sdk_launch_headless(
    smoke_exe: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """``tg.launch(headless=True)``: the start-up path behind every ``tg_app`` test."""
    dump_dir = tmp_path / "crash-dumps"
    for key, value in build_app_env(smoke_exe, tmp_path).items():
        if os.environ.get(key) != value:
            monkeypatch.setenv(key, value)
    _suppress_crash_dialogs()
    t0 = time.monotonic()
    launch_error = ""
    try:
        session = tg.launch(
            exe_path=smoke_exe,
            headless=True,
            language="ja",
            timeout=STARTUP_TIMEOUT,
            check_version=False,
        )
    except tg.ToriGraphError as exc:
        launch_error = str(exc)
    if launch_error:
        # Reported outside the except block so the crash report is not buried in a chain.
        m = re.search(r"\(code (-?\d+)\)", launch_error)
        _head, _sep, stderr_text = launch_error.partition("\nstderr:\n")
        pytest.fail(
            crash_report(
                f"tg.launch(headless=True) failed: {launch_error.splitlines()[0]}",
                rc=int(m.group(1)) if m else None,
                dump_dir=dump_dir,
                stderr_text=stderr_text,
                elapsed=time.monotonic() - t0,
            )
        )
    proc = session.process
    assert proc is not None

    def report(headline: str) -> str:
        return crash_report(
            headline, rc=proc.poll(), dump_dir=dump_dir, elapsed=time.monotonic() - t0
        )

    try:
        exercise_session(session, tmp_path, report)
        assert proc.poll() is None, report("ToriGraph ended during the session")
    finally:
        session.close()
    assert not _list_dumps(dump_dir), report("A crash dump was written")

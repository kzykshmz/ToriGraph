"""Permanent regression tests for Round 1 Swarm deep audit findings (SDK, scripts, RPC)."""
from __future__ import annotations

import os
import socket
import threading
from pathlib import Path
from unittest import mock

import pytest

import torigraph as tg
from torigraph import client as tg_client
from torigraph import pptx as tg_pptx

REPO = Path(__file__).resolve().parents[2]


def test_resolve_tcp_auth_token_does_not_leak_env_to_non_loopback(monkeypatch):
    monkeypatch.setenv("TORIGRAPH_RPC_TOKEN", "super-secret-token")
    assert tg_client._resolve_tcp_auth_token("127.0.0.1", 12345) == "super-secret-token"
    assert tg_client._resolve_tcp_auth_token("127.attacker.example", 12345) == ""


def test_tcp_transport_rejects_null_auth_reply_and_bad_unicode_port():
    with pytest.raises(tg_client.TransportError):
        tg_client._parse_tcp_port("²", "tcp://127.0.0.1:²")
    with pytest.raises(tg_client.TransportError):
        tg_client._parse_tcp_port("99999", "tcp://127.0.0.1:99999")

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    port = srv.getsockname()[1]

    def handle():
        try:
            conn, _ = srv.accept()
            with conn:
                conn.recv(4096)
                conn.sendall(b"null\n")
        finally:
            srv.close()

    t = threading.Thread(target=handle, daemon=True)
    t.start()
    with pytest.raises((tg_client.RpcError, tg_client.TransportError)):
        tg_client._TcpTransport("127.0.0.1", port, timeout=2.0, token="abc")
    t.join(timeout=2.0)


def test_tcp_transport_blank_line_respects_deadline():
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    port = srv.getsockname()[1]
    stop = threading.Event()

    def handle():
        try:
            conn, _ = srv.accept()
            with conn:
                while not stop.is_set():
                    try:
                        conn.sendall(b"\n")
                    except OSError:
                        break
                    stop.wait(0.05)
        finally:
            srv.close()

    t = threading.Thread(target=handle, daemon=True)
    t.start()
    try:
        with pytest.raises(tg_client.TransportError):
            tg_client._TcpTransport("127.0.0.1", port, timeout=0.35, token="abc")
    finally:
        stop.set()
        t.join(timeout=2.0)


def test_tcp_transport_enforces_max_line_bytes():
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    port = srv.getsockname()[1]
    stop = threading.Event()

    def handle():
        try:
            conn, _ = srv.accept()
            with conn:
                chunk = b"x" * (1024 * 1024)
                for _ in range(80):
                    if stop.is_set():
                        break
                    try:
                        conn.sendall(chunk)
                    except OSError:
                        break
        finally:
            srv.close()

    t = threading.Thread(target=handle, daemon=True)
    t.start()
    try:
        with pytest.raises(tg_client.TransportError):
            tg_client._TcpTransport("127.0.0.1", port, timeout=3.0, token="abc")
    finally:
        stop.set()
        t.join(timeout=2.0)


def test_session_reconnect_marks_unusable_on_failure():
    fake_tr = mock.MagicMock()
    fake_tr.endpoint = "tcp://127.0.0.1:1"
    s = tg_client.Session(fake_tr)
    s._reconnect_info = ("tcp://127.0.0.1:1", 0.2, None)
    with pytest.raises(tg.ToriGraphDisconnectedError):
        s.reconnect(timeout=0.2)
    assert s.usable is False


def test_pptx_scaled_rect_emu_rejects_overflow():
    with pytest.raises(ValueError):
        tg_pptx._scaled_rect_emu(10000, 10000, 1e305, (0, 0, 100000, 100000), center=True)


def _load_static_hygiene_module():
    import importlib.util
    import sys

    spec = importlib.util.spec_from_file_location(
        "check_static_hygiene", REPO / "scripts" / "check_static_hygiene.py"
    )
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    spec.loader.exec_module(mod)
    return mod


def test_static_hygiene_catches_single_char_delete_later():
    mod = _load_static_hygiene_module()
    m = mod.DELETE_LATER_RE.search("w->deleteLater();")
    assert m is not None and m.group(1) == "w"


def test_static_hygiene_catches_dot_access_block_signals_before_delete_later():
    mod = _load_static_hygiene_module()
    findings = mod._scan_lifecycle_and_i18n_rules(
        "sample.cpp",
        ["obj.blockSignals(true);", "obj.deleteLater();"],
        {},
        set(),
    )
    assert any(f.rule == "qt5-disconnect-before-delete-later" for f in findings)

    closed_findings = mod._scan_lifecycle_and_i18n_rules(
        "sample.cpp",
        ["obj.blockSignals(true);", "obj.blockSignals(false);", "obj.deleteLater();"],
        {},
        set(),
    )
    assert not any(f.rule == "qt5-disconnect-before-delete-later" for f in closed_findings)

    disc_findings = mod._scan_lifecycle_and_i18n_rules(
        "sample.cpp",
        ["obj.disconnect();", "obj.deleteLater();"],
        {},
        set(),
    )
    assert any(f.rule == "qt5-disconnect-before-delete-later" for f in disc_findings)


def test_tcp_transport_strips_ipv6_brackets(monkeypatch):
    seen: list[tuple[str, int]] = []

    def fake_create_connection(addr, timeout=None):
        seen.append(addr)
        raise OSError("sentinel-no-connect")

    monkeypatch.setattr(tg_client.socket, "create_connection", fake_create_connection)

    with pytest.raises(tg_client.TransportError) as direct_exc:
        tg_client._TcpTransport("[::1]", 12345, timeout=1.0, token="abc")
    assert seen == [("::1", 12345)]
    assert "tcp://[::1]:12345" in str(direct_exc.value)

    seen.clear()
    with pytest.raises(tg_client.TransportError):
        tg_client._parse_and_connect_transport("tcp://[::1]:12345", timeout=1.0, token="abc")
    assert seen == [("::1", 12345)]


def test_ps1_scripts_have_utf8_bom():
    for rel in ("scripts/register-ole.ps1", "scripts/ci-install-biz-udpgothic.ps1"):
        raw = (REPO / rel).read_bytes()
        assert raw.startswith(b"\xef\xbb\xbf"), f"Missing UTF-8 BOM: {rel}"
        raw.decode("utf-8-sig")


@pytest.mark.app
def test_rpc_swarm_v111_bounds_and_overflow_guards():
    exe = os.environ.get("TORIGRAPH_EXE") or None
    app = tg.launch(headless=True, exe_path=exe, timeout=60.0)
    try:
        t = app.create_table(
            name="SwarmBounds",
            data={"X": [0, 1, 2, 3, 4, 5], "Y": [1, 2, 3, 4, 5, 6]},
        )

        # P0: stats.correlation with 65536 duplicate cols must NOT overflow/crash
        with pytest.raises(tg.ToriGraphError):
            app.call("stats.correlation", {"table": t.name, "cols": [0] * 65536})

        # P1: stats.pca with 5000 duplicate cols must return error or deduplicate cleanly
        try:
            app.call("stats.pca", {"table": t.name, "cols": [0] * 5000})
        except tg.ToriGraphError:
            pass

        g = app.plot_xy(t, y_cols=[1], style="line_symbol")

        # Round 2: graph.set_panel_labels preserves font_pt=0 auto/default sentinel
        pl_res = app.call(
            "graph.set_panel_labels",
            {"graph": g.name, "enabled": True, "font_pt": 0},
        )
        assert pl_res.get("panel_labels", {}).get("font_pt", pl_res.get("font_pt")) == 0

        # P1: analysis.compare_models unbounded poly order
        with pytest.raises(tg.ToriGraphError):
            app.call(
                "analysis.compare_models",
                {"graph": g.name, "models": ["poly2147483647", "Linear"]},
            )

        # P1 / Round 2: graph.add_inset_layer asymmetric huge rect rejects without adding a layer
        layers_before = g.info()["layer_count"]
        with pytest.raises(tg.ToriGraphError):
            app.call("graph.add_inset_layer", {"graph": g.name, "rect": [1e300, 1e300, 0.5, 1e300]})
        assert g.info()["layer_count"] == layers_before

        # P1: graph.fit_page_to_layers huge margin_px
        try:
            res = app.call("graph.fit_page_to_layers", {"graph": g.name, "margin_px": 1073741824})
            assert isinstance(res, dict)
        except tg.ToriGraphError:
            pass

        # P2: signal.smooth int overflow
        with pytest.raises(tg.ToriGraphError):
            app.call("signal.smooth", {"graph": g.name, "left_points": 2147483647, "right_points": 0})

        # P1: app.batch exponential token expansion (per-step errors return ok=False dict)
        steps = [{"method": "table.set_column_meta", "params": {"table": t.name, "col": 0, "comment": "A" * 1024}}]
        for _ in range(12):
            steps.append({
                "method": "table.set_column_meta",
                "params": {"table": t.name, "col": 0, "comment": "$prev.comment$prev.comment$prev.comment$prev.comment"},
            })
        res1 = app.call("app.batch", {"steps": steps})
        assert res1["ok"] is False
        assert res1["error"]["code"] == -32602
        assert "8 MiB" in res1["error"]["message"]

        # Round 2: app.batch recursive expansion cumulative char cap (200x repeated large string)
        res2 = app.call(
            "app.batch",
            {
                "steps": [
                    {
                        "method": "table.set_column_meta",
                        "params": {"table": t.name, "col": 0, "comment": "B" * (256 * 1024)},
                    },
                    {
                        "method": "table.set_column_meta",
                        "params": {"table": t.name, "col": 0, "comment": ["$steps[0].comment"] * 200},
                    },
                ]
            },
        )
        assert res2["ok"] is False
        assert res2["error"]["code"] == -32602
        assert "32 MiB" in res2["error"]["message"]

        # Round 3: app.batch empty-string / empty-array entries must NOT charge 0 chars
        t_empty = app.create_table(
            name="EmptyBatchTbl",
            data={"S": [""] * 20000},
        )
        res3 = app.call(
            "app.batch",
            {
                "steps": [
                    {
                        "method": "table.get_column_data",
                        "params": {"table": t_empty.name, "col": 0, "compact": True},
                    },
                    {
                        "method": "table.get_info",
                        "params": {"table": t_empty.name, "x": ["$steps[0].data"] * 1000},
                    },
                ]
            },
        )
        assert res3["ok"] is False
        assert res3["error"]["code"] == -32602
        assert "32 MiB" in res3["error"]["message"]

        assert app.ping()
    finally:
        app.close()


def test_pptx_pure_python_difat_limit_message():
    from torigraph import pptx as tg_pptx

    streams = [
        ("A", b"a" * (4 * 1024 * 1024)),
        ("B", b"b" * (4 * 1024 * 1024)),
    ]
    with pytest.raises(ValueError) as exc_info:
        tg_pptx._build_cfb_pure_python(streams, tg_pptx._CLSID_TORIGRAPH_BYTES)
    assert "DIFAT" in str(exc_info.value)


def test_launch_cleans_temp_files_on_popen_value_error(tmp_path):
    import glob
    import sys
    import tempfile

    before_dirs = set(glob.glob(os.path.join(tempfile.gettempdir(), "torigraph_rpc_port_*")))
    before_logs = set(glob.glob(os.path.join(tempfile.gettempdir(), "torigraph_rpc_stderr_*.log")))
    with pytest.raises(ValueError):
        tg.launch(exe_path=sys.executable, extra_args=["bad\x00arg"], timeout=1.0)
    after_dirs = set(glob.glob(os.path.join(tempfile.gettempdir(), "torigraph_rpc_port_*")))
    after_logs = set(glob.glob(os.path.join(tempfile.gettempdir(), "torigraph_rpc_stderr_*.log")))
    assert after_dirs == before_dirs
    assert after_logs == before_logs


def test_tcp_transport_rejects_nonfinite_and_negative_timeout():
    from torigraph import client as tg_client

    for bad_timeout in (float("nan"), float("inf"), float("-inf"), -1.0, 0.0):
        with pytest.raises(tg_client.TransportError):
            tg_client._TcpTransport("127.0.0.1", 1, timeout=bad_timeout, token="tok")


def test_parse_tcp_port_and_version_tuple_reject_huge_digit_strings():
    from torigraph import client as tg_client

    with pytest.raises(tg_client.TransportError):
        tg_client._parse_tcp_port("9" * 5000, "tcp://127.0.0.1:huge")
    with pytest.raises(ValueError):
        tg_client._version_tuple("1." + "9" * 5000)


def test_session_reconnect_marks_unusable_on_keyboard_interrupt(monkeypatch):
    from torigraph import client as tg_client

    class _DummyTransport:
        def __init__(self):
            self.closed = False
            self.endpoint = "tcp://127.0.0.1:1"

        def close(self):
            self.closed = True

    tr = _DummyTransport()
    s = tg_client.Session(tr)
    s._reconnect_info = ("tcp://127.0.0.1:1", 0.2, None)

    def _raise_ki(*_args, **_kwargs):
        raise KeyboardInterrupt()

    monkeypatch.setattr(tg_client, "_parse_and_connect_transport", _raise_ki)
    with pytest.raises(KeyboardInterrupt):
        s.reconnect(timeout=0.2)
    assert tr.closed
    assert not s.usable


def test_tcp_transport_auth_error_code_overflow_and_float():
    for bad_code_json in (b"1e309", b"-32601.9"):
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.bind(("127.0.0.1", 0))
        srv.listen(1)
        port = srv.getsockname()[1]

        def handle(code_bytes=bad_code_json, s=srv):
            try:
                conn, _ = s.accept()
                with conn:
                    conn.recv(4096)
                    conn.sendall(
                        b'{"jsonrpc":"2.0","id":0,"error":{"code":'
                        + code_bytes
                        + b',"message":"bad"}}\n'
                    )
            finally:
                s.close()

        t = threading.Thread(target=handle, daemon=True)
        t.start()
        with pytest.raises((tg_client.RpcError, tg_client.TransportError)):
            tg_client._TcpTransport("127.0.0.1", port, timeout=2.0, token="abc")
        t.join(timeout=2.0)


def test_session_reconnect_invalid_timeout_preserves_live_session():
    class _LiveTransport:
        def __init__(self):
            self.closed = False
            self.endpoint = "tcp://127.0.0.1:1"

        def close(self):
            self.closed = True

    tr = _LiveTransport()
    s = tg_client.Session(tr)
    s._reconnect_info = ("tcp://127.0.0.1:1", 0.2, None)
    for bad_timeout in (float("nan"), float("inf"), -1.0, 0.0, True):
        with pytest.raises(tg_client.TransportError):
            s.reconnect(timeout=bad_timeout)
        assert not tr.closed
        assert s.usable


def test_session_call_invalid_rpc_timeout_preserves_live_session():
    class _LiveTransport:
        def __init__(self):
            self.closed = False
            self.endpoint = "tcp://127.0.0.1:1"

        def send_line(self, raw_req, timeout):
            tg_client._validate_timeout(timeout)
            return '{"jsonrpc":"2.0","id":1,"result":{"ok":true}}'

        def close(self):
            self.closed = True

    tr = _LiveTransport()
    s = tg_client.Session(tr)
    for bad_timeout in (float("nan"), float("inf"), -1.0, 0.0, True):
        with pytest.raises(tg_client.TransportError):
            s.call("ping", rpc_timeout=bad_timeout)
        assert not tr.closed
        assert s.usable


def test_launch_rejects_invalid_timeout_before_spawning():
    import sys

    with mock.patch("subprocess.Popen") as popen_mock:
        for bad_timeout in (float("nan"), float("inf"), -1.0, 0.0, True):
            with pytest.raises(tg_client.TransportError):
                tg.launch(exe_path=sys.executable, timeout=bad_timeout)
        assert popen_mock.call_count == 0


def test_huge_finite_timeout_rejected_cleanly():
    import sys

    class _LiveTransport:
        def __init__(self):
            self.closed = False
            self.endpoint = "tcp://127.0.0.1:1"

        def send_line(self, raw_req, timeout):
            tg_client._validate_timeout(timeout)
            return '{"jsonrpc":"2.0","id":1,"result":{"ok":true}}'

        def close(self):
            self.closed = True

    tr = _LiveTransport()
    s = tg_client.Session(tr)
    s._reconnect_info = ("tcp://127.0.0.1:1", 0.2, None)
    for bad_timeout in (1e10, 1e300):
        with pytest.raises(tg_client.TransportError):
            tg_client._TcpTransport("127.0.0.1", 1, timeout=bad_timeout, token="abc")
        with pytest.raises(tg_client.TransportError):
            s.reconnect(timeout=bad_timeout)
        assert not tr.closed
        assert s.usable
        with pytest.raises(tg_client.TransportError):
            s.call("ping", rpc_timeout=bad_timeout)
        assert not tr.closed
        assert s.usable
        with mock.patch("subprocess.Popen") as popen_mock:
            with pytest.raises(tg_client.TransportError):
                tg.launch(exe_path=sys.executable, timeout=bad_timeout)
            assert popen_mock.call_count == 0


def test_register_ole_ps1_progid_hardening_and_bom_lf():
    import re

    ps1_path = REPO / "scripts" / "register-ole.ps1"
    raw = ps1_path.read_bytes()
    assert raw.startswith(b"\xef\xbb\xbf"), "register-ole.ps1 must keep UTF-8 BOM"
    assert b"\r\n" not in raw, "register-ole.ps1 must use LF-only line endings"

    text = raw.decode("utf-8-sig")
    assert r"\A\{[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}\}\z" in text
    assert r"\A(?=.{3,64}\z)[A-Za-z][A-Za-z0-9_-]*\.[A-Za-z0-9._-]+\z" in text
    assert "$reservedClassesKeys" in text
    for key in ("CLSID", "Interface", "TypeLib", "AppID", "Wow6432Node"):
        assert f'"{key}"' in text

    reserved = {
        "CLSID",
        "Interface",
        "TypeLib",
        "AppID",
        "MIME",
        "Wow6432Node",
        "Applications",
        "Local Settings",
        "SystemFileAssociations",
        "*",
        "Directory",
        "Drive",
        "Folder",
    }
    py_pat = re.compile(r"\A(?=.{3,64}\Z)[A-Za-z][A-Za-z0-9_-]*\.[A-Za-z0-9._-]+\Z")

    def allowed(prog_id: str) -> bool:
        return (
            prog_id not in reserved
            and bool(py_pat.search(prog_id))
            and ".." not in prog_id
            and not prog_id.endswith(".")
        )

    assert allowed("ToriGraph.Graph.1")
    assert allowed("SciDAVis.Graph.1")
    for bad in (
        "CLSID",
        "Interface",
        "TypeLib",
        "AppID",
        "ToriGraph",
        "ToriGraph..1",
        "ToriGraph.1.",
        "ToriGraph.Graph.1\n",
        "A." + "x" * 65,
    ):
        assert not allowed(bad), f"expected reject for {bad!r}"


def test_export_graphs_to_pptx_validates_inputs_before_mutating_session(tmp_path):
    import types

    calls: list[str] = []

    class _MockSession:
        def call(self, method, params=None, **kwargs):
            calls.append(method)
            if method == "graph.list":
                return {"graphs": ["Graph1"]}
            if method == "graph.get_info":
                return {"name": "Graph1", "width_cm": 8.5, "height_cm": 6.5}
            return {"ok": True}

    fake_pptx = types.SimpleNamespace(
        Presentation=lambda *a, **kw: types.SimpleNamespace(slide_width=0, slide_height=0, slides=[]),
        util=types.SimpleNamespace(Emu=lambda v: v),
    )

    sess = _MockSession()
    out_pptx = tmp_path / "out.pptx"
    with mock.patch.object(tg_pptx, "_import_pptx", return_value=(fake_pptx, None, None, None)):
        with pytest.raises((ValueError, TypeError)):
            tg_pptx.export_graphs_to_pptx(
                sess,
                out_pptx,
                ["Graph1"],
                preset="isij",
                box=[(1.0, 2.0, 3.0, 4.0), (1.0, 2.0, 3.0, 4.0)],  # length mismatch for 1 graph
            )
        assert "graph.apply_style_preset" not in calls
        assert "graph.auto_layout" not in calls

        calls.clear()
        with pytest.raises((ValueError, TypeError)):
            tg_pptx.export_graphs_to_pptx(
                sess,
                out_pptx,
                ["Graph1"],
                preset="isij",
                box=[(1.0, 2.0, "bad")],  # non-numeric width
            )
        assert "graph.apply_style_preset" not in calls
        assert "graph.auto_layout" not in calls

        calls.clear()
        with pytest.raises((ValueError, TypeError)):
            tg_pptx.export_graphs_to_pptx(
                sess,
                out_pptx,
                ["Graph1"],
                preset="isij",
                replace=[{"bad": 1}],
            )
        assert "graph.apply_style_preset" not in calls
        assert "graph.auto_layout" not in calls




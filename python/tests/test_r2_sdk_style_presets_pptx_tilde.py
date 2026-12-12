"""Offline tests for #550:
1. export_graphs_to_pptx / Session.to_pptx / GraphProxy.to_pptx tilde `~` expansion
   on `path` and `deck` (preserving Windows `~name` short-form filenames).
2. Session.list_style_presets / save_style_preset / delete_style_preset SDK wrappers
   and read-only batch guard for app.list_style_presets.
"""

from __future__ import annotations

import json
import os
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional

import pytest

from torigraph.client import BatchReadError, RpcError, Session


class RecordingTransport:
    """Fake JSON-RPC transport that records requests and returns configurable results."""

    endpoint = "fake://record"

    def __init__(self, responder: Optional[Any] = None) -> None:
        self.sent: List[Dict[str, Any]] = []
        self._pending: List[bytes] = []
        self._responder = responder

    def send_line(self, payload: bytes, timeout: Optional[float] = None) -> None:
        req = json.loads(payload.decode("utf-8"))
        self.sent.append(req)
        if self._responder is not None:
            result = self._responder(req)
        else:
            result = {"ok": True}
        reply = {"jsonrpc": "2.0", "id": req["id"], "result": result}
        self._pending.append(json.dumps(reply).encode("utf-8"))

    def recv_line(self, timeout: Optional[float] = None) -> bytes:
        return self._pending.pop(0)

    def close(self) -> None:
        pass


def test_session_style_preset_methods_and_batch_guard() -> None:
    def _respond(req: Dict[str, Any]) -> Dict[str, Any]:
        method = req["method"]
        if method == "app.list_style_presets":
            return {
                "ok": True,
                "count": 1,
                "file": "presets.json",
                "presets": [{"id": "isij_85mm", "name": "ISIJ 1-Column", "built_in": True}],
            }
        if method == "app.save_style_preset":
            return {
                "ok": True,
                "id": req["params"].get("id", "custom_12345678"),
                "name": req["params"].get("name", "Custom"),
            }
        if method == "app.delete_style_preset":
            return {"ok": True, "id": req["params"]["id"]}
        return {"ok": True}

    rec = RecordingTransport(_respond)
    app = Session(rec)

    presets = app.list_style_presets()
    assert rec.sent[-1]["method"] == "app.list_style_presets"
    assert rec.sent[-1]["params"] == {}
    assert presets == [{"id": "isij_85mm", "name": "ISIJ 1-Column", "built_in": True}]

    saved = app.save_style_preset(
        "lab_custom",
        "Lab Custom 90mm",
        page_width_mm=90.0,
        target_dpi=600,
        bold_title=False,
        curve_width=1.5,
        symbol_size=8,
        slide_paste_percent=125.0,
    )
    assert rec.sent[-1]["method"] == "app.save_style_preset"
    assert rec.sent[-1]["params"] == {
        "id": "lab_custom",
        "name": "Lab Custom 90mm",
        "page_width_mm": 90.0,
        "target_dpi": 600,
        "bold_title": False,
        "curve_width": 1.5,
        "symbol_size": 8,
        "slide_paste_percent": 125.0,
    }
    assert saved == {"ok": True, "id": "lab_custom", "name": "Lab Custom 90mm"}

    # Omitted parameters stay omitted so the server preserves defaults/existing preset values.
    app.save_style_preset("lab_custom", target_dpi=300)
    assert rec.sent[-1]["params"] == {"id": "lab_custom", "target_dpi": 300}

    deleted = app.delete_style_preset("lab_custom")
    assert rec.sent[-1]["method"] == "app.delete_style_preset"
    assert rec.sent[-1]["params"] == {"id": "lab_custom", "reset": False}
    assert deleted == {"ok": True, "id": "lab_custom"}

    reset_res = app.delete_style_preset("isij_85mm", reset=True)
    assert rec.sent[-1]["params"] == {"id": "isij_85mm", "reset": True}
    assert reset_res == {"ok": True, "id": "isij_85mm"}

    # app.list_style_presets is read-only and must raise BatchReadError inside with app.batch():
    with app.batch():
        with pytest.raises(BatchReadError):
            app.list_style_presets()


def _make_emf(w_hm: int = 8333, h_hm: int = 8333) -> bytes:
    import ctypes
    import ctypes.wintypes as wt

    gdi32 = ctypes.windll.gdi32
    gdi32.CreateEnhMetaFileW.restype = wt.HANDLE
    gdi32.CloseEnhMetaFile.restype = wt.HANDLE
    gdi32.CloseEnhMetaFile.argtypes = [wt.HANDLE]
    gdi32.GetEnhMetaFileBits.argtypes = [wt.HANDLE, wt.UINT, ctypes.c_void_p]
    gdi32.DeleteEnhMetaFile.argtypes = [wt.HANDLE]
    gdi32.Rectangle.argtypes = [wt.HANDLE, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    gdi32.CreateEnhMetaFileW.argtypes = [wt.HANDLE, wt.LPCWSTR, ctypes.POINTER(wt.RECT), wt.LPCWSTR]
    rc = wt.RECT(0, 0, w_hm, h_hm)
    dc = gdi32.CreateEnhMetaFileW(None, None, ctypes.byref(rc), None)
    gdi32.Rectangle(dc, 10, 10, 200, 200)
    h = gdi32.CloseEnhMetaFile(dc)
    n = gdi32.GetEnhMetaFileBits(h, 0, None)
    buf = ctypes.create_string_buffer(n)
    gdi32.GetEnhMetaFileBits(h, n, buf)
    gdi32.DeleteEnhMetaFile(h)
    return buf.raw


class _FakePptxTransport:
    endpoint = "fake://pptx"

    def __init__(self, emf: bytes) -> None:
        self._emf = emf
        self._pending: List[bytes] = []

    def send_line(self, payload: bytes, timeout: Optional[float] = None) -> None:
        req = json.loads(payload.decode("utf-8"))
        method = req["method"]
        params = req.get("params", {})
        if method == "app.list_windows":
            res: Dict[str, Any] = {"windows": [{"name": "Graph1", "type": "MultiLayer"}]}
        elif method == "graph.export_ole":
            Path(params["emf_path"]).write_bytes(self._emf)
            res = {
                "prog_id": "ToriGraph.Graph.1",
                "graph": params["graph"],
                "width_mm": 83.33,
                "height_mm": 83.33,
                "sciprj_xml": "proj of " + params["graph"],
                "embed_scope": "graph",
            }
        elif method == "graph.get_info":
            ax = {"enabled": True, "title_font_pt": 12.9, "numbers_font_pt": 12.9}
            res = {
                "layers": [
                    {"axes": {"x": ax, "y": ax, "top": {"enabled": False}, "right": {"enabled": False}}}
                ]
            }
        else:
            raise RpcError(-32601, f"Unexpected method: {method}")
        self._pending.append(json.dumps({"jsonrpc": "2.0", "id": req["id"], "result": res}).encode("utf-8"))

    def recv_line(self, timeout: Optional[float] = None) -> bytes:
        return self._pending.pop(0)

    def close(self) -> None:
        pass


@pytest.mark.skipif(sys.platform != "win32", reason="Windows-only: builds EMF through GDI")
def test_to_pptx_expands_tilde_and_preserves_tilde_prefixed_filenames(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    pptx = pytest.importorskip("pptx", reason="python-pptx is not installed")
    from torigraph.pptx import export_graphs_to_pptx

    home_dir = tmp_path / "home"
    work_dir = tmp_path / "work"
    home_dir.mkdir()
    work_dir.mkdir()
    monkeypatch.setenv("HOME", str(home_dir))
    monkeypatch.setenv("USERPROFILE", str(home_dir))
    monkeypatch.chdir(work_dir)

    emf = _make_emf()
    sess = Session(_FakePptxTransport(emf))

    # 1. export_graphs_to_pptx: path="~/out.pptx" expands ~/ to Path.home()
    res1 = export_graphs_to_pptx(sess, "~/out.pptx", graphs=["Graph1"])
    expected_out1 = home_dir / "out.pptx"
    assert Path(res1["path"]) == expected_out1
    assert expected_out1.is_file()
    assert not (work_dir / "~").exists()

    # 2. deck="~/tpl.pptx" via Session.to_pptx & GraphProxy.to_pptx expands ~/ to Path.home()
    tpl_home = home_dir / "tpl.pptx"
    prs = pptx.Presentation()
    prs.slides.add_slide(prs.slide_layouts[6])
    prs.save(str(tpl_home))

    res2 = sess.to_pptx("~/from_tpl.pptx", graphs=["Graph1"], deck="~/tpl.pptx")
    expected_out2 = home_dir / "from_tpl.pptx"
    assert Path(res2["path"]) == expected_out2
    assert expected_out2.is_file()
    # Original slide from tpl.pptx + 1 newly added slide = 2 slides
    assert len(pptx.Presentation(str(expected_out2)).slides) == 2

    res_proxy = sess.graph("Graph1").to_pptx("~/from_proxy.pptx", deck="~/tpl.pptx")
    assert Path(res_proxy["path"]) == home_dir / "from_proxy.pptx"
    assert (home_dir / "from_proxy.pptx").is_file()

    # 3. Same ~/tpl.pptx for both path and deck without overwrite=True raises ValueError
    with pytest.raises(ValueError, match="equals source deck"):
        sess.to_pptx("~/tpl.pptx", graphs=["Graph1"], deck="~/tpl.pptx")

    # 4. Backslash ~\ on Windows also expands to USERPROFILE
    if os.name == "nt":
        res_bs = sess.to_pptx("~\\sub\\bs.pptx", graphs=["Graph1"])
        assert Path(res_bs["path"]) == home_dir / "sub" / "bs.pptx"
        assert (home_dir / "sub" / "bs.pptx").is_file()

    # 5. Windows short/tilde-prefixed filenames (~draft.pptx) stay in cwd, NOT home_dir
    tpl_cwd = work_dir / "~tpl_draft.pptx"
    prs2 = pptx.Presentation()
    prs2.slides.add_slide(prs2.slide_layouts[6])
    prs2.save(str(tpl_cwd))

    res_draft = sess.to_pptx("~draft.pptx", graphs=["Graph1"], deck="~tpl_draft.pptx")
    assert Path(res_draft["path"]) == work_dir / "~draft.pptx"
    assert (work_dir / "~draft.pptx").is_file()
    assert not (home_dir / "draft.pptx").exists()

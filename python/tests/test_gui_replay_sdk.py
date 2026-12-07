"""SDK-only tests (no ToriGraph process) for the gui.* operation recording / replay methods."""

from __future__ import annotations

import json
import os
from typing import Any, Dict, List, Optional

import pytest

from torigraph.client import Session


class _Transport:
    endpoint = "fake://gui"

    def __init__(self) -> None:
        self.sent: List[Dict[str, Any]] = []
        self._pending: List[bytes] = []

    def send_line(self, payload: bytes, timeout: Optional[float] = None) -> None:
        req = json.loads(payload.decode("utf-8"))
        self.sent.append(req)
        reply = {"jsonrpc": "2.0", "id": req["id"], "result": {"ok": True}}
        self._pending.append(json.dumps(reply).encode("utf-8"))

    def recv_line(self, timeout: Optional[float] = None) -> bytes:
        return self._pending.pop(0)

    def close(self) -> None:
        pass


@pytest.fixture()
def tr() -> _Transport:
    return _Transport()


@pytest.fixture()
def app(tr: _Transport) -> Session:
    return Session(tr)


def test_record_start_stop_send_absolute_paths(app: Session, tr: _Transport) -> None:
    app.gui_record_start("ops.json", record_hover=True)
    app.gui_record_status()
    app.gui_record_stop(include_recording=False)
    assert [r["method"] for r in tr.sent] == [
        "gui.record_start",
        "gui.record_status",
        "gui.record_stop",
    ]
    start = tr.sent[0]["params"]
    assert start["path"] == os.path.abspath("ops.json")
    assert start["record_hover"] is True
    assert "path" not in tr.sent[2]["params"]
    assert tr.sent[2]["params"]["include_recording"] is False


def test_replay_accepts_dict_or_path(app: Session, tr: _Transport) -> None:
    rec = {"format": "torigraph-gui-recording", "version": 1, "events": []}
    app.gui_replay(rec, speed=0, screenshot="after.png")
    p = tr.sent[-1]["params"]
    assert tr.sent[-1]["method"] == "gui.replay"
    assert p["recording"] == rec and "path" not in p
    assert p["speed"] == 0 and p["screenshot"] == os.path.abspath("after.png")
    assert "rpc_timeout" not in p

    app.gui_replay("ops.json")
    p = tr.sent[-1]["params"]
    assert p["path"] == os.path.abspath("ops.json") and "recording" not in p


def test_replay_needs_a_recording(app: Session) -> None:
    with pytest.raises(ValueError):
        app.gui_replay()
    with pytest.raises(ValueError):
        app.gui_replay("a.json", path="b.json")


def test_gui_introspection_and_action_methods(app: Session, tr: _Transport) -> None:
    app.gui_tree(window="main", name_contains="Ribbon", max_depth=4)
    app.gui_click(object_name="RibbonQuickGuideBtn", mods=["ctrl"])
    app.gui_key(shortcut="Ctrl+Z", object_name="plainInput")
    app.gui_screenshot("shot.png", target="active")
    app.gui_layout_lint("Graph1", auto_adjust=True)

    assert [r["method"] for r in tr.sent] == [
        "gui.tree",
        "gui.click",
        "gui.key",
        "gui.screenshot",
        "gui.layout_lint",
    ]
    assert tr.sent[0]["params"]["name_contains"] == "Ribbon"
    assert tr.sent[0]["params"]["max_depth"] == 4
    assert tr.sent[1]["params"]["object_name"] == "RibbonQuickGuideBtn"
    assert tr.sent[1]["params"]["mods"] == ["ctrl"]
    assert tr.sent[2]["params"]["shortcut"] == "Ctrl+Z"
    assert tr.sent[3]["params"]["path"] == os.path.abspath("shot.png")
    assert tr.sent[3]["params"]["target"] == "active"
    assert tr.sent[4]["params"] == {"graph": "Graph1", "auto_adjust": True}

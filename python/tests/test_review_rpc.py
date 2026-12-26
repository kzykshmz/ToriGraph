"""Regression tests for the JSON-RPC server and the Python SDK transport / data coercion."""

from __future__ import annotations

from pathlib import Path
from typing import Any, Dict

import pytest

import torigraph as tg

FAILING_STEP = {"method": "table.get_info", "params": {"table": "no such table"}}


def _set_cell(table: str) -> Dict[str, Any]:
    return {"method": "table.set_cell", "params": {"table": table, "row": 0, "col": 0, "value": 1}}


def _failed_batch(app: tg.Session, first: Dict[str, Any]) -> None:
    res = app.call("app.batch", commands=[first, FAILING_STEP])
    assert res["ok"] is False and res["rolled_back"] is True


def _assert_unsaved(app: tg.Session) -> None:
    with pytest.raises(tg.ToriGraphError, match="unsaved changes"):
        app.call("app.new_project", force=False)


# --------------------------------------------------------------------------- app.batch rollback


def test_rolled_back_batch_keeps_unsaved_changes(tg_app: tg.Session, tmp_path: Path) -> None:
    tg_app.call("app.new_project", force=True)
    try:
        # untitled project
        tg_app.create_table({"x": [1.0, 2.0]}, name="Unsaved")
        _failed_batch(tg_app, _set_cell("Unsaved"))
        _assert_unsaved(tg_app)

        # project on disk: unmodified stays unmodified, modified stays modified
        tg_app.call("app.save_project", path=str(tmp_path / "日本語 p.sciprj"))
        _failed_batch(tg_app, _set_cell("Unsaved"))
        tg_app.call("table.set_cell", table="Unsaved", row=1, col=0, value=7)
        _failed_batch(tg_app, _set_cell("Unsaved"))
        _assert_unsaved(tg_app)
        assert tg_app.call("table.get_column_data", table="Unsaved", col=0)["data"] == [1.0, 7.0]
    finally:
        tg_app.call("app.new_project", force=True)


def test_rolled_back_batch_keeps_saved_project_unmodified(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    tg_app.call("app.new_project", force=True)
    tg_app.create_table({"x": [1.0, 2.0]}, name="Saved")
    tg_app.call("app.save_project", path=str(tmp_path / "saved.sciprj"))
    _failed_batch(tg_app, _set_cell("Saved"))
    tg_app.call("app.new_project", force=False)  # nothing to lose: accepted


def test_rolled_back_batch_on_emptied_project_is_still_modified(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """The rollback paths without a snapshot (no window / one untouched table) as well."""
    path = str(tmp_path / "p.sciprj")
    tg_app.call("app.new_project", force=True)
    try:
        tg_app.create_table({"x": [1.0]}, name="T")
        tg_app.call("app.save_project", path=path)
        tg_app.call("app.close_window", name="T")
        _failed_batch(tg_app, {"method": "table.create", "params": {"name": "Tmp"}})
        assert tg_app.info()["window_count"] == 0
        _assert_unsaved(tg_app)

        tg_app.call("table.create", name="Blank", rows=3, cols=2)
        _failed_batch(tg_app, _set_cell("Blank"))
        assert tg_app.info()["window_count"] == 1
        _assert_unsaved(tg_app)
    finally:
        tg_app.call("app.new_project", force=True)

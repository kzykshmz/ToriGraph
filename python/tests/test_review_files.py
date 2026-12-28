"""Regression tests for files written by the SDK (review round 10)."""

from __future__ import annotations

import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import torigraph as tg


def test_two_programs_save_the_same_compressed_project(
    torigraph_exe: Path, tmp_path: Path
) -> None:
    target = tmp_path / "shared.sciprj.gz"
    with (
        tg.launch(exe_path=torigraph_exe, headless=True) as a,
        tg.launch(exe_path=torigraph_exe, headless=True) as b,
        tg.launch(exe_path=torigraph_exe, headless=True) as reader,
        ThreadPoolExecutor(2) as pool,
    ):
        rows = 20000
        for app, factor in ((a, 1.0), (b, 3.0)):
            app.create_table({"x": [i * factor + 0.123 for i in range(rows)]}, name="T")

        def save(app: tg.Session, delay: float) -> bool:
            time.sleep(delay)
            return bool(app.save_project(target)["ok"])

        for round_no in range(8):
            # One waits for the other, and the file and its backup can be opened.
            assert all(pool.map(save, (a, b), (0.0, 0.02 * (round_no % 4))))
            for path in (target, Path(f"{target}~")):
                if path.exists():
                    reader.open_project(path, force=True)
                    assert reader.call("table.get_info", table="T")["rows"] >= rows, (round_no, path)
    assert sorted(p.name for p in tmp_path.iterdir()) == [target.name, target.name + "~"]


def test_preset_saved_by_name_can_be_changed_and_deleted(tg_app: tg.Session) -> None:
    first = tg_app.save_style_preset(name="PZ-files", legend_pt=9, target_dpi=450)
    try:
        assert first["id"]
        again = tg_app.save_style_preset(name="PZ-files", legend_pt=20)
        assert again["id"] == first["id"]
        found = [p for p in tg_app.list_style_presets() if p["name"] == "PZ-files"]
        assert [(p["id"], p["legend_pt"], p["target_dpi"]) for p in found] == [
            (first["id"], 20, 450)
        ]
    finally:
        tg_app.delete_style_preset(first["id"])
    assert not [p for p in tg_app.list_style_presets() if p["name"] == "PZ-files"]

"""Live regressions for windows that are closed while something still works on them."""

from __future__ import annotations

import pytest

import torigraph as tg


@pytest.mark.parametrize("how", ["close_window", "new_project", "remove_layer"])
def test_vertical_cursor_of_a_layer_deleted_last(tg_app: tg.Session, how: str) -> None:
    """R8-lifecycle-3: the cursor of layer 2 watches layer 1, which is deleted before it."""
    tg_app.new_project(force=True)
    table = tg_app.create_table({"X": list(range(12)), "Y": [i * i for i in range(12)]}, name="CurT")
    tg_app.plot_xy(table, "X", ["Y"], name="CurG")
    tg_app.call("graph.add_layer", graph="CurG")
    tg_app.call("plot.add_curve", graph="CurG", table="CurT", y_col="Y", x_col="X", layer=1)
    tg_app.call("gadget.attach", graph="CurG", type="vertical_cursor", layer=1, x=5)
    if how == "close_window":
        tg_app.close_window("CurG")
    elif how == "remove_layer":
        tg_app.call("graph.remove_layer", graph="CurG", layer=0)
    else:
        tg_app.new_project(force=True)
    left = {"close_window": ["CurT"], "remove_layer": ["CurG", "CurT"], "new_project": []}[how]
    assert sorted(w["name"] for w in tg_app.list_windows()) == left
    tg_app.new_project(force=True)

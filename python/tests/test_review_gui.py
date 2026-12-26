"""Live regressions for page size and zoom found in the independent review."""

from __future__ import annotations

from typing import Any, Dict

import pytest

import torigraph as tg


@pytest.mark.parametrize("before", [1.45, 0.5])
def test_set_page_size_with_zoom_gives_that_size_at_once(tg_app: tg.Session, before: float) -> None:
    """lead-2: a px page zoomed to 145 % kept the zoomed size when set back to zoom 1.0."""
    table = tg_app.create_table(name="PageT", data={"x": [1, 2, 3], "y": [1, 4, 9]})
    g = tg_app.plot_xy(table, "x", "y", graph_name="PageG")

    def set_page(width: int, height: int, zoom: float) -> Dict[str, Any]:
        res = tg_app.call("graph.set_page_size", graph=g.name, width=width, height=height, unit="px", zoom=zoom)
        return {k: res[k] for k in ("page_width", "page_height", "page_zoom")}

    try:
        for width, height, zoom in [(800, 600, before), (800, 600, 1.0), (2000, 1500, before)]:
            want = {"page_width": width, "page_height": height, "page_zoom": zoom}
            assert set_page(width, height, zoom) == want
            info = tg_app.call("graph.get_info", graph=g.name)
            assert (info["page_width"], info["page_height"]) == (width, height)
    finally:
        tg_app.close_window(g)
        tg_app.close_window(table)

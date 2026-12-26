"""Live regressions for graph layout and rendering found in the independent review."""

from __future__ import annotations

import torigraph as tg


def test_auto_layout_separates_tick_labels_of_linked_layers(tg_app: tg.Session) -> None:
    """R1-graph-1: the top ln k label and the first label of the linked 1000/T top axis overlap.

    graph.inspect said healthy=true (it only compared labels within one layer), so auto_layout
    had nothing to do and the exported figure kept the overlap that gui_layout_lint reports.
    """
    sample = tg_app.load_sample_dataset("arrhenius_diffusion", auto_plot=False)
    cols = [c["name"] for c in tg_app.table(sample["table"]).info()["columns"]]
    res = tg_app.arrhenius(
        table=sample["table"], temp_col=cols[0], rate_col=cols[1], celsius=False
    )
    g = tg_app.graph(res["graph"])
    try:
        g.isij_style()
        g.auto_layout()
        tg_app.call("graph.apply_style_preset", graph=g.name, preset="lab_slide_83mm")

        before = g.inspect()
        linked = [
            w
            for w in before["warnings"]
            if w["code"] == "TICK_LABEL_COLLISION" and "other_layer" in w["details"]
        ]
        assert len(linked) == 1, before["warnings"]
        assert {linked[0]["layer"], linked[0]["details"]["other_layer"]} == {0, 1}
        assert before["healthy"] is False
        tick_pt = g.info()["layers"][0]["axes"]["y"]["numbers_font_pt"]

        healed = g.auto_layout()
        assert healed["healthy"] is True, healed
        lint = tg_app.gui_layout_lint(graph=g.name)
        assert lint["clean"] is True, lint
        # margin is added on the axis; the tick font of the slide preset stays
        assert g.info()["layers"][0]["axes"]["y"]["numbers_font_pt"] == tick_pt
        assert g.auto_layout()["actions"] == []
    finally:
        tg_app.close_window(g)
        tg_app.close_window(tg_app.table(sample["table"]))

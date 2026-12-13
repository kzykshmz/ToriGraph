"""Live regressions for #719 (to_pptx preset preservation & post-preset auto_layout) and
#720 (app.set_ui_style invalid param returns -32602 Invalid params)."""

from __future__ import annotations

import math
from pathlib import Path

import pytest

import torigraph as tg


def test_to_pptx_lab_slide_preserves_cjk_kissinger_and_heals_isij_arrhenius(
    tg_app: tg.Session, tmp_path: Path
) -> None:
    """#719 #1:
    1) Kissinger with lab_slide_style + CJK title + auto_layout() must NOT collapse when
       exported via to_pptx(..., preset='lab_slide_83mm').
    2) Arrhenius with isij_style + auto_layout() must auto-heal via auto_layout() when
       exported via to_pptx(..., preset='lab_slide_83mm').
    """
    pytest.importorskip("pptx", reason="python-pptx is needed for to_pptx")

    # 1. Kissinger + lab_slide_style + CJK title + auto_layout -> to_pptx(..., preset="lab_slide_83mm")
    r_gas = 8.314462618
    ed_true_kj = 179.34
    tp_k = [520.0, 540.0, 560.0, 580.0]
    betas = [(t * t) * math.exp(38.0 - (ed_true_kj * 1000.0) / (r_gas * t)) for t in tp_k]
    t_kis = tg_app.create_table(
        {"HeatingRate": betas, "Tp_C": [t - 273.15 for t in tp_k]},
        name="R10_KisTbl",
    )
    kis_res = tg_app.analyze_kissinger(
        t_kis,
        rate_col="HeatingRate",
        temp_col="Tp_C",
        rate_in_k_per_hour=False,
        temp_in_celsius=True,
        top_axis_in_celsius=True,
    )
    g_kis = tg_app.graph(kis_res["graph"])
    g_kis.lab_slide_style()
    g_kis.set_title("熱脱離ピークのキッシンジャー解析 (活性化エネルギー)")
    g_kis.auto_layout()

    # 2. Arrhenius + isij_style + auto_layout -> to_pptx(..., preset="lab_slide_83mm")
    s_arr = tg_app.load_sample_dataset("arrhenius_diffusion", auto_plot=False)
    arr_cols = [c["name"] for c in tg_app.table(s_arr["table"]).info()["columns"]]
    arr_res = tg_app.arrhenius(
        table=s_arr["table"], temp_col=arr_cols[0], rate_col=arr_cols[1], celsius=False
    )
    g_arr = tg_app.graph(arr_res["graph"])
    g_arr.isij_style()
    g_arr.auto_layout()

    try:
        out_kis = tmp_path / "r10_kissinger.pptx"
        res_kis = tg_app.to_pptx(out_kis, [g_kis], preset="lab_slide_83mm", overwrite=True)
        assert out_kis.is_file() and out_kis.stat().st_size > 1000
        assert res_kis["placements"][0]["effective_scale"] == pytest.approx(1.4, abs=1e-2)
        ins_kis = g_kis.inspect()
        assert ins_kis.get("healthy") is True, ins_kis
        lint_kis = tg_app.gui_layout_lint(graph=g_kis.name)
        assert lint_kis.get("clean") is True, lint_kis

        out_arr = tmp_path / "r10_arrhenius.pptx"
        res_arr = tg_app.to_pptx(out_arr, [g_arr], preset="lab_slide_83mm", overwrite=True)
        assert out_arr.is_file() and out_arr.stat().st_size > 1000
        assert res_arr["placements"][0]["effective_scale"] == pytest.approx(1.4, abs=1e-2)
        assert g_arr.info().get("applied_style_preset") == "lab_slide_83mm"
        ins_arr = g_arr.inspect()
        assert ins_arr.get("healthy") is True, ins_arr
        lint_arr = tg_app.gui_layout_lint(graph=g_arr.name)
        assert lint_arr.get("clean") is True, lint_arr
    finally:
        for obj in (g_arr, g_kis, tg_app.table(s_arr["table"]), t_kis):
            try:
                tg_app.close_window(obj)
            except Exception:
                pass


def test_set_ui_style_invalid_param_returns_32602(tg_app: tg.Session) -> None:
    """#720 #1: app.set_ui_style rejects invalid/empty styles with -32602 (not -32601)."""
    prev = tg_app.get_ui_style()["style"]
    try:
        r_tori = tg_app.set_ui_style("torigraph", persist=False)
        assert r_tori["ok"] is True and r_tori["style"] == "torigraph"

        r_orig = tg_app.set_ui_style("origin", persist=False)
        assert r_orig["ok"] is True and r_orig["style"] == "origin"

        for bad in ("invalid_style", ""):
            with pytest.raises(tg.RpcError) as exc_info:
                tg_app.set_ui_style(bad, persist=False)
            assert exc_info.value.code == -32602, exc_info.value
            assert {"torigraph", "origin"} <= set(exc_info.value.available or [])

        assert tg_app.get_ui_style()["style"] == "origin"
    finally:
        tg_app.set_ui_style(prev, persist=False)

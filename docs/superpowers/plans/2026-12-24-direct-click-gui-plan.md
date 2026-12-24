# ToriGraph Direct-Click GUI Overhaul & Remote High-Speed Swarm Convergence Plan

> **For agentic workers:** Follow every global constraint and verify with Release + ASan/UBSan + lint + real Xvfb GUI screenshots.

**Goal:** Overhaul ToriGraph's `GUI 1.0.0` workspace and on-graph direct-click interaction so hovering and single-clicking any frame edge, tick number, axis title, graph title, legend row, text annotation, or curve highlights it and opens a unified, labeled 2-row Smart Popover Card alongside an always-expanded right-hand Object Manager + Live Property Inspector and side-by-side MDI data+graph layout. Provision a repeatable Out-of-Tree Linux build, GCC ASan+UBSan, and isolated-Xvfb test harness and converge with 3 consecutive clean reviews from brand-new independent swarm auditors.

**Architecture:** Non-export hover/selection overlay widgets on `Graph`, border hit-testing in `CanvasPicker` and sub-part classification in `ScalePicker`, labeled 2-row inline-editing `GraphMiniToolbar` cards with click-to-focus `QLineEdit`s and `LayerFrameKeeper`, default-expanded `GraphInspectorDock` for active graphs, smart side-by-side `ApplicationWindow` placement + toolbar/menu button, and Suite 221 regression tests.

**Tech Stack:** C++17, Qt5 Widgets/Svg/OpenGL, Qwt5, CMake + Ninja + `mold` + `ccache` + PCH, GCC ASan/UBSan, Xvfb, Python 3.12 (`pytest`, `ruff`).

**Spec:** `docs/superpowers/specs/2026-12-24-direct-click-gui-design.md`

## Global Constraints
- Always keep `TORIGRAPH_NO_OLE_REGISTER=1`, `QT_OPENGL=software`, `LIBGL_ALWAYS_SOFTWARE=1`, `QT_FONT_DPI=96`. Do NOT `git push`.
- Zero competitor branding leaks (`"OriginPro"`, `"Origin風"`, `"Origin"`) in any user-facing label, tooltip, menu item, button text, or `accessibleName`.
- Never call `blockSignals(true)` or no-arg `disconnect()` before `deleteLater()`. Never use bare `registerExtraTranslation()` on short/generic strings. Give new interactive widgets unique `setObjectName(...)` and descriptive `setAccessibleName(...)`.
- Preserve existing `GraphMiniToolbar::TargetType`, `objectName`s, slot names, initial `Qt::WindowDoesNotAcceptFocus`, and `LayerFrameKeeper` frame-rect invariance.
- Keep Linux build dirs (`~/tg-build-release`, `~/tg-build-asan`), `~/tg-harness`, `~/bin/tg-dev`, and `~/bin/tg-swarm-run` out-of-tree.

## Review Focus
1. Top/Right mirror frame click (`xTop`/`yRight` in Box Inward style) resolves to primary axis (`xBottom`/`yLeft`) Min/Max/Step and syncs mirror axis.
2. `ScaleDraw::divideByFactor()` scaled axes display divided values and commit `entered * divFactor` raw bounds/step.
3. Invalid / Log10 / Inverted scale inputs reject `NaN`, non-numeric, `Min == Max`, negative `Step`, or `<= 0` on Log10 without mutating the plot, while preserving `QwtScaleEngine::Inverted`.
4. Legend per-row rename preserves `\l(n)` / `\c{n}` prefix token and other legend lines, converts shorthand/tags via `CanvasInlineTextEditor::normalizeTypedRichText`, and pushes 1 Undo snapshot.
5. Lifecycle / snapshot Undo under ASan while a popover `QLineEdit` is focused or dropdown `QMenu` is open causes zero Use-After-Free.

## Phases
- [x] Phase 0: Initialize `/swarm` roster & save spec/plan docs
- [ ] Phase 1: Install Linux dependencies, dual Out-of-Tree builds (`~/tg-build-release`, `~/tg-build-asan`), `~/tg-harness`, `~/bin/tg-dev`, `~/bin/tg-swarm-run`, and idempotent `/home/antigravity/env-setup.sh`
- [ ] Phase 2 Task 1: 4-edge frame hit-testing, axis sub-part detection, and hover/selection highlights (`Graph`, `CanvasPicker`, `ScalePicker`, `TitlePicker`)
- [ ] Phase 2 Task 2: Smart 2-row popover header/focus infrastructure & `TargetAxis` scale/step/frame-width/tick-font controls (`GraphMiniToolbar`)
- [ ] Phase 2 Task 3: 1-click unified label editing card for `TargetAxisTitle`, `TargetGraphTitle`, and `TargetLegend` (`GraphMiniToolbar`, `CanvasPicker`)
- [ ] Phase 2 Task 4: Default-expanded `GraphInspectorDock` for active graphs + smart side-by-side MDI placement & `OriginTbStd_TileSideBySideBtn` (`GraphInspectorDock`, `ApplicationWindow`, `OriginStyleToolbars`, `OriginStyleMenus`)
- [ ] Phase 2 Task 5: Permanent Suite 221 (`scidavis/src/ole_test_suites_221.cpp`) + `tg_suite221` fast target + multi-DPI visual QA
- [ ] Phase 3: Independent 3-consecutive-clean-review convergence loop with brand-new fresh swarm auditor each round
- [ ] Phase 4: Final verification gate (`lint`, Release all suites, ASan+UBSan touched suites, Python offline tests) & local commit

# Migrating `.opju` / `.opj` Projects to ToriGraph (`GUI 1.0.0`)

**English** | [日本語](origin-migration.ja.md)

[← Documentation Hub](README.md) · [Getting Started](getting-started.md) · [PowerPoint OLE](powerpoint-ole.md) · [Troubleshooting](troubleshooting.md)

This guide helps researchers transitioning from `.opju` / `.opj` workflows to **ToriGraph 1.1.0 (`GUI 1.0.0`)**—covering `.opju` and `.opj` project import, English/Japanese terminology mapping, key `1.0.0` defaults, and `v1.1.0` editing ergonomics (1-click direct graph editing, auto-expanding Object Manager + Live Property Inspector, and side-by-side `Table | Graph` tiling).

---

## 1. Importing `.opju` and `.opj` Projects

### `.opju` (Unicode Project Format) — Always Built-In

Every ToriGraph build includes a native `.opju` importer (`ImportOPJU`) supporting both **ZIP-based `.opju`** and **CPYUA / CPYU** containers.

- **How to import:** Drag and drop a `.opju` file onto the ToriGraph window, or click **File → Open** / **File → Import → Import Origin OPJ…**.
- **What gets imported:**
  - Folder hierarchy, workbooks/tables, matrices, and notes
  - Column metadata: **Long Name**, **Units**, **Comments**, and column designations (**X / Y / yEr** etc.)
  - **2D multi-layer graphs:** curve types, colors, line/symbol styles, axis titles, axis ranges, logarithmic scales, gridlines, legends, and text annotations
- **Codepage auto-detection:** For CPYUA `.opju` files containing 8-bit text, ToriGraph automatically detects **UTF-8**, **Shift-JIS / CP932**, **Windows-1252**, **GBK**, **EUC-KR**, and **Big5** (and supports explicit Windows codepage overrides when needed).
- **Post-import check:** Visual rendering is not 100% identical for complex custom templates, LabTalk scripts, or proprietary graph types. Always review imported graphs and apply a ToriGraph style preset or tweak via the **Graph Inspector** (`Ctrl+Shift+I` / `Alt+8`).

### Legacy Binary Formats (`.opj`, `.ogw`, `.ogm`, `.ogg`, `.org`)

- Supported when ToriGraph is built with `-DORIGIN_IMPORT=ON` (using `liborigin`, included in official Windows release packages).
- If a legacy `.opj` fails to parse cleanly, re-save it as **`.opju`** before importing into ToriGraph.

---

## 2. Terminology & `GUI 1.0.0` Workflow Mapping (EN / JA)

| Legacy Concept | ToriGraph `GUI 1.0.0` (English UI) | ToriGraph `GUI 1.0.0` (日本語 UI) | Notes / Where to Find It |
|---|---|---|---|
| **Workbook / Worksheet** | **Workbook / Worksheet** | **ワークブック / ワークシート** | Multi-sheet tabs at bottom (`[Sheet1] [Sheet2] [+]`), switch with `Ctrl+PageUp` / `Ctrl+PageDown` (supports 200+ sheets). New tables default to `A, B, C` short names. |
| **Long Name / Units / Comments** | **Long Name / Units / Comments** | **長い名前 / 単位 / コメント** | Double-click header rows directly, or press `Ctrl+Q` / **Col Props** (`列設定`). Auto-populates axis titles & legends. |
| **Set Column Values** | **`F(x)=` Formula Bar / Set Column Values** (`Ctrl+Q`) | **`F(x)=` 数式バー / 列値の設定** (`Ctrl+Q`) | Supports cross-table formulas (`col("SrcTbl/B")`, `tablecol("SrcTbl", "B")`, `cell("SrcTbl/B", i)`) with automatic rewriting on column insert/move/delete. |
| **Column Designation (X/Y/yEr)** | **Set Column(s) As → X / Y / Y Error** | **列の役割を設定 → X / Y / Y 誤差** | Right-click column header → **Set Column(s) As**, or use the **Column** toolbar. |
| **Graph Window / Layer** | **Graph / Layer** | **グラフ / レイヤー** | New graph windows open sized snugly to the page. Add layers via **Add Linked Top-X / Right-Y Layer** or **Add Zoom Inset Layer**. |
| **Object Manager & Inspector** | **Graph Inspector Dock** (`Ctrl+Shift+I` / `Alt+8`) | **グラフインスペクタ** (`Ctrl+Shift+I` / `Alt+8`) | Top pane: **Object Manager** (`Page → Layer → Curves/Legend/Annotations`). Bottom pane: 4 live tabs (**Overall / 全体**, **Axis / 軸**, **Curve / 曲線**, **Legend / 凡例**). |
| **Plot Details** | **Plot Details** | **プロットの詳細** | Double-click any curve or spectrogram, or click **Details…** in the Inspector. Supports additive Drop Lines and per-curve Data Labels. |
| **Axis Dialog** | **Axes Dialog** | **軸と目盛り** | Double-click any axis or tick label; common edits (including Major/Minor Tick Length in `px`) live directly in the Inspector **Axis** tab. |
| **Merge Graph Windows** | **Merge Graphs** | **グラフ結合** | Combine multiple graph windows into a multi-panel layout. |
| **Theme / Copy Format** | **Style Presets / Copy & Paste Format** (`Ctrl+Alt+C` / `Ctrl+Alt+V`) | **スタイルプリセット / 書式のコピー・貼り付け** (`Ctrl+Alt+C` / `Ctrl+Alt+V`) | Built-in presets (`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`) plus custom user presets and dialog themes (`F7`). |
| **Graph Template (`.otpu`)** | **Graph Template (`.qpt`)** | **テンプレート (`.qpt`)** | Save/open reusable graph layouts as `.qpt`. |
| **Green Lock (Dynamic Recalculation)** | **Per-Link Recalculate (Auto / Manual / Disabled)** | **リンク単位の自動再計算 (自動 / 手動 / 無効)** | Independent per-link mode for 14 operations (fits, smoothing, interpolation, integration, differentiation, normalization, filters) + worksheet-only links + status-bar indicator. |
| **Mask Data / Mask Region** | **Mask Data Points / Mask Region (ROI)** | **データ点をマスク / 矩形領域をマスク (ROI)** | Also **Unmask** (`マスク解除`) and **Unmask Region (ROI)** (`矩形領域のマスク解除 (ROI)`). Masked points are excluded from fits and analyses. |
| **Peak Analyzer** | **Peak Analyzer** | **ピーク解析** | Baseline subtraction (5 modes incl. ALS), automatic peak finding, multi-peak nonlinear fitting (11 profiles), peak integration. |
| **Gadgets (Quick Fit, Integrate, Stats…)** | **Interactive ROI Gadgets** | **ガジェット** | 14 ROI modes: **Region Stats**, **Quick Fit**, **Quick Peaks**, **Quick Sigmoidal**, **Integrate**, **Interpolate**, **FFT**, **Rise Time**, **Cluster**, **Mask/Unmask Region**, **Differentiate**, **Intersect**, **2D Integrate**. |
| **Data Reader** | **Data Reader** (`3` on 2D graph in `GUI 1.0.0`) | **データ読取カーソル** (`GUI 1.0.0` で `3`) | Press `Esc` or `2` (Pointer) or click **Mode: …** on the bottom status bar to return to Pointer mode. |
| **Copy Page (to PowerPoint)** | **Copy for PowerPoint (Editable)** (`Ctrl+J` on graph in `GUI 1.0.0`, `Ctrl+Shift+O` in Ribbon) / **Send to PowerPoint (.pptx)…** | **PowerPoint 用にコピー (編集可能)** / **PowerPoint へ送る (.pptx)…** | Native `ToriGraph.Graph.1` OLE embedding + vector EMF preview. See [PowerPoint OLE](powerpoint-ole.md). |

---

## 3. Key Workflow Differences to Know

1. **Formula Syntax (`F(x)=` vs LabTalk):**
   ToriGraph worksheet formulas use standard mathematical syntax (e.g., `col("Stress") / 1000`, `col("SrcTbl/B") + 1`, or `sin(col("A"))`) rather than LabTalk `col(B)[i]` scripting. Note that in `1.0.0`, `log(x)` is base-10 (`ln(x)` is natural logarithm). For multi-step data transformations, use the built-in **Python Automation Console** (`Ctrl+Alt+Y` in `GUI 1.0.0`) or the `torigraph` Python SDK.
2. **Numeric Columns with Mixed Text:**
   Just like lab spreadsheets, entering `"BelowDL"` or `"ND"` into an individual cell of a numeric column keeps the column in `Numeric` mode (`_tg_mixed_texts`) and preserves the text across sorting, row insertion, and `.sciprj` saves.
3. **Slide Sizing Habit (`lab_slide_83mm`):**
   If your lab pastes `83.3 mm` square graphs enlarged to `140%` in PowerPoint (`11.7 cm` square), use ToriGraph's **`lab_slide_83mm`** preset (`83.3 × 83.3 mm`, `12.9 pt` axis/tick text, `11.5 pt` legend text). **Send to PowerPoint (.pptx)…** and `to_pptx()` automatically place it at **140%** so text reads at **18 pt** on a 16:9 slide.
4. **1.0.0 Journal Defaults:**
   New 2D graphs default to a **1 px box frame**, **4 px major / 2 px minor inward ticks**, **transparent layer/canvas backgrounds**, **non-bold Arial**, **data points drawn in front of axes**, and **snug graph subwindows** matching the physical page.
5. **Date/Time Column Arithmetic:**
   ToriGraph converts dates to numeric days using wall-clock `1970-01-01 00:00` without timezone shifts (unlike Julian day offsets). See [Troubleshooting](troubleshooting.md#8-compatibility--numerical-behavior-notes) if exchanging numeric date serials.
6. **Project File Format:**
   ToriGraph saves projects as **`.sciprj`** (or compressed **`.sciprj.gz`**). `.opju` and `.opj` files are imported into a ToriGraph project rather than edited in place.
7. **`v1.1.0` Direct Editing & Workspace Ergonomics:**
   ToriGraph `1.1.0` adds 1-click direct graph editing popovers, an auto-expanding **Object Manager** synced with the live **Property Inspector**, and side-by-side **`Table | Graph`** tiling so imported projects and source worksheets can be refined together without modal dialog trips.

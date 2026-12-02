# Migrating from Origin / OriginPro to ToriGraph

[← Documentation Hub](README.md) · [Getting Started](getting-started.md) · [PowerPoint OLE](powerpoint-ole.md) · [Troubleshooting](troubleshooting.md)

This guide helps Origin and OriginPro users transition smoothly to **ToriGraph**—covering `.opju` / `.opj` project import, UI terminology mapping in both English and Japanese, and workflow equivalents.

---

## 1. Importing Origin Projects (`.opju` and `.opj`)

### `.opju` (Origin 2018+ Unicode Projects) — Always Built-In

Every ToriGraph build includes a native `.opju` importer (`ImportOPJU`) supporting both **ZIP-based `.opju`** and **CPYUA / CPYU** containers.

- **How to import:** Drag and drop a `.opju` file onto the ToriGraph window, or click **File → Open** / **Home → Import → Import Origin OPJ…**.
- **What gets imported:**
  - Folder hierarchy, workbooks/tables, matrices, and notes
  - Column metadata: **Long Name**, **Units**, **Comments**, and column designations (**X / Y / yEr** etc.)
  - **2D multi-layer graphs:** curve types, colors, line/symbol styles, axis titles, axis ranges, logarithmic scales, gridlines, legends, and text annotations
- **Codepage auto-detection:** For CPYUA `.opju` files containing 8-bit text, ToriGraph automatically detects **UTF-8**, **Shift-JIS / CP932**, **Windows-1252**, **GBK**, **EUC-KR**, and **Big5** (and supports explicit Windows codepage overrides when needed).
- **Post-import check:** Visual parity is not 100% identical to Origin (especially complex custom templates, LabTalk scripts, or Origin-only graph types). Always review imported graphs and apply a ToriGraph style preset or tweak via the Graph Inspector if needed.

### Legacy Binary Formats (`.opj`, `.ogw`, `.ogm`, `.ogg`, `.org`)

- Supported when ToriGraph is built with `-DORIGIN_IMPORT=ON` (using `liborigin`).
- If your binary build does not include legacy `.opj` support—or if a legacy `.opj` fails to parse cleanly—open it in Origin and re-save it as **`.opju`** before importing into ToriGraph.

---

## 2. Origin → ToriGraph Terminology & UI Mapping (EN / JA)

| Origin / OriginPro Concept | ToriGraph (English UI) | ToriGraph (日本語 UI) | Notes / Where to Find It |
|---|---|---|---|
| **Workbook / Worksheet** | **Workbook / Worksheet** | **ワークブック / ワークシート** | Multi-sheet tabs at bottom (`[Sheet1] [Sheet2] [+]`), switch with `Ctrl+PageUp` / `Ctrl+PageDown` (supports 200+ sheets). |
| **Long Name / Units / Comments** | **Long Name / Units / Comments** | **長い名前 / 単位 / コメント** | Double-click header rows directly, or click **Col Props** (`列設定`). Auto-populates axis titles & legends. |
| **Set Column Values** | **`F(x)=` Formula Bar** | **`F(x)=` 数式バー** | Double-click the `F(x)=` header row, use **Col Props**, or **Worksheet → Formula F(x)=**. Uses muParser/Python expressions rather than LabTalk. |
| **Column Designation (X/Y/yEr)** | **Set Column(s) As → X / Y / Y Error** | **列の役割を設定 → X / Y / Y 誤差** | Right-click column header → **Set Column(s) As**. |
| **Graph Window / Layer** | **Graph / Layer** | **グラフ / レイヤー** | Add layers via **Add Linked Top-X / Right-Y Layer** or **Add Zoom Inset Layer**. |
| **Object Manager & Inspector** | **Graph Inspector Dock** (`Ctrl+Shift+I`) | **グラフインスペクタ** (`Ctrl+Shift+I`) | Top pane: **Object Manager** (`Page → Layer → Curves/Legend/Annotations`). Bottom pane: 4 live tabs (**Overall / 全体**, **Axis / 軸**, **Curve / 曲線**, **Legend / 凡例**). |
| **Plot Details** | **Plot Details** | **プロットの詳細** | Double-click any curve, or click **Details…** in the Inspector. |
| **Axis Dialog** | **Axes Dialog** | **軸と目盛り** | Double-click any axis or tick label; common edits (including Major/Minor Tick Length in `px`) live directly in the Inspector **Axis** tab. |
| **Merge Graph Windows** | **Merge Graphs** | **グラフ結合** | Combine multiple graph windows into a multi-panel layout. |
| **Theme / Copy Format** | **Style Presets / Copy & Paste Format** | **スタイルプリセット / 書式のコピー・貼り付け** | Built-in presets (`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`) plus custom user presets. |
| **Graph Template (`.otpu`)** | **Graph Template (`.qpt`)** | **テンプレート (`.qpt`)** | Save/open reusable graph layouts as `.qpt`. |
| **Green Lock (Dynamic Recalculation)** | **Auto Recalculate (Green Lock)** | **自動再計算 (グリーンロック)** | Supports **Auto Recalculate**, **Manual Recalculate** (`手動再計算`), **Disable Recalculation** (`再計算を無効化`), and **Recalculate Pending Links Now**. Works for fits, smoothing, differentiation, normalization, IIR/SavGol/wavelet filters. |
| **Mask Data / Mask Region** | **Mask Data Points / Mask Region (ROI)** | **データ点をマスク / 矩形領域をマスク (ROI)** | Also **Unmask** (`マスク解除`) and **Unmask Region (ROI)** (`矩形領域のマスク解除 (ROI)`). Masked points are excluded from fits and analyses. |
| **Peak Analyzer** | **Peak Analyzer** | **ピーク解析** | Baseline subtraction (5 modes incl. ALS), automatic peak finding, multi-peak nonlinear fitting (11 profiles), peak integration. |
| **Gadgets (Quick Fit, Integrate, Stats…)** | **Interactive ROI Gadgets** | **ガジェット** | **Vertical Cursor**, **Delta Cursor**, **Region Stats**, **Quick Fit**, **Quick Peaks**, **Quick Sigmoidal**, **Integrate**, **Interpolate**, **FFT**, **Rise Time**, **Cluster**, **Differentiate**, **Intersect**, **2D Integrate**, **Image Profile**. |
| **Data Reader** | **Data Reader** (`Ctrl+D` on graph) | **データ読取カーソル** | Press `Esc` or click **Mode: …** on the bottom status bar to return to Pointer mode. |
| **Copy Page (to PowerPoint)** | **Copy for PowerPoint** (`Ctrl+C`) / **Send to PowerPoint** | **PowerPoint 用にコピー** / **PowerPoint へ送る** | Native `ToriGraph.Graph.1` OLE embedding + vector EMF preview. See [PowerPoint OLE](powerpoint-ole.md). |

---

## 3. Key Workflow Differences to Know

1. **Formula Syntax (`F(x)=` vs LabTalk):**
   ToriGraph worksheet formulas use standard mathematical syntax (e.g., `col("Stress") / 1000` or `sin(col("A"))`) rather than Origin's LabTalk `col(B)[i]` scripting. For complex multi-step data transformations, use the built-in **Python Automation Console** or the `torigraph` Python SDK.
2. **Slide Sizing Habit (`lab_slide_83mm`):**
   If your lab copies 8.2-inch Origin pages at 40% and scales them to 140% in PowerPoint, use ToriGraph's **`lab_slide_83mm`** (**Lab Slide (18pt)**) preset. It creates an `83.3 × 83.3 mm` page with `12.9 pt` axis/tick text and `11.5 pt` legend text, and **Send to PowerPoint** / `to_pptx()` automatically places it at **140%** so it reads at **18 pt** on a 16:9 slide.
3. **v3.0.1 Transparent Background & Data-in-Front Defaults:**
   New ToriGraph graphs default to transparent layer/canvas backgrounds (0% opacity white) and draw data points in front of axis ticks/frames (`setDataInFront(true)`).
4. **Date/Time Column Arithmetic:**
   ToriGraph v3.0.1 converts dates to numeric days using wall-clock `1970-01-01 00:00` without timezone shifts (unlike Origin's Julian day offset). See [Troubleshooting](troubleshooting.md#8-compatibility--numerical-behavior-notes) if exchanging numeric date serials with older versions.
5. **Project File Format:**
   ToriGraph saves projects as **`.sciprj`** (or compressed **`.sciprj.gz`**). Origin `.opju` files are imported into a ToriGraph project rather than edited in place.

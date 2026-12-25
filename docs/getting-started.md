# Getting Started with ToriGraph

**English** | [日本語](getting-started.ja.md)

[← Documentation Hub](README.md) · [Main README](../README.md)

Welcome to **ToriGraph 1.1.0 (`GUI 1.0.0`)**. This guide walks you through installation, the **`GUI 1.0.0`** workspace layout, importing Excel/CSV/instrument data, creating publication-grade figures with the journal defaults introduced in `1.0.0+` (standard in `1.1.0`), exporting to PowerPoint, and managing settings and updates.

---

## 1. Installation (Windows)

Choose the installation method that fits your workflow:

| Option | Package / Entry Point | Key Highlights |
|---|---|---|
| **All-in-One Installer** *(Recommended)* | `ToriGraph-1.1.0-win64-setup.exe` ([GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest)) | Built with Inno Setup 6. Installs per-user by default (**no administrator privileges required**). Bundles Qt 5, GSL, muParser, fit plugins, and full EN/JA UI; registers the `ToriGraph.Graph.1` Windows OLE server; installs the `torigraph` Python wheel offline into detected Python 3.8+ environments; associates `.sciprj` files; sets `TORIGRAPH_EXE` and user `PATH`. |
| **Portable ZIP** | `ToriGraph-1.1.0-win64-portable.zip` | Extract anywhere and run `ToriGraph.exe` with no installer. To enable PowerPoint OLE double-click editing, run `scripts/register-ole.ps1 -Mode Install` once (see [PowerPoint OLE Integration](powerpoint-ole.md)). |
| **Source Build** | Git repository (`CMake` + MSVC / `vcpkg` or `.deps`) | Build from source with full C++ tests and optional legacy `.opj` import (`-DORIGIN_IMPORT=ON`). See [INSTALL.md](../INSTALL.md). |

> **First-launch SmartScreen note:** Because ToriGraph release binaries are currently unsigned, Windows SmartScreen may show *"Windows protected your PC"* on first run. After verifying the download against `SHA256SUMS.txt` from the official GitHub Releases page, click **More info** → **Run anyway**.

> **Tutorial Video (~3 min):** Watch [`ToriGraph-1.0.0-Tutorial.mp4`](https://github.com/kzykshmz/ToriGraph/releases/tag/v1.0.0) on GitHub Releases for a live walkthrough of `GUI 1.0.0` plotting, curve fitting, editable PowerPoint OLE, and the bilingual interface.

---

## 2. Workspace & UI Tour (`GUI 1.0.0`)

ToriGraph 1.1.0 launches by default in **`GUI 1.0.0`**, a clean classic-menu and 4-edge toolbar workspace built for scientific plotting and multi-window analysis:

- **Classic Menu Bar & 4-Edge Toolbars:** Contextual toolbars (`Standard`, `Column`, `Format`, `Tools`, `2D Graphs`, `Graph`) dock cleanly along the top and edges and update automatically when you switch between worksheets, 2D graphs, matrices, and 3D plots.
- **Left Dock Side Rail:** Vertical side tabs on the left edge let you toggle **Project Explorer**, **Results Log**, **Command Window**, and **Object Manager / Graph Inspector** without losing canvas space.
- **Live Status Bar:** Displays the active window target (`[Book1]Sheet1!` or `Graph1 (Layer 1)`), live worksheet selection statistics (`Count`, `Sum`, `Mean`, `SD`), current cell coordinates (`R1C1`), and a clickable **Auto Recalculate** indicator (`Auto` / `Manual` / `Disabled`).
- **Auto-Expanding Graph Inspector Dock (`290 px`, `Ctrl+Shift+I` or `Alt+8`):** Automatically expands on the right during graph editing with two panes:
  - **Object Manager** (top): Tree of `Page → Layer 1..N → Curves / Legend / Annotations` with live visibility checkboxes, line/symbol swatches, Z-order reordering, and one-click delete.
  - **4-Tab Live Property Inspector** (bottom): **Overall**, **Axis** (scales, tick labels, **Major/Minor Tick Length** in `px`, reference lines), **Curve** (line/symbol/error/spectrogram styling, fractional widths, palettes), and **Legend** (legends, text annotations, titles).
- **1-Click Direct Canvas Editing Popovers (v1.1.0):** Hovering graph elements displays a `#2563EB` highlight and pointing-hand cursor. Single-click to edit in place:
  - **4 borders**: scale range, tick step, line width, inward ticks, and Log10 scale
  - **Tick numbers**: font, size (with 4-axis sync), Bold/Italic (`B`/`I`), and color
  - **Axis / plot titles, legend rows & text annotations**: titles, legend rows including line + symbol style, and text annotations with `x₂`, `x²`, Greek `αβγ`, and typography controls
- **Automatic `Table | Graph` Side-by-Side Tiling (v1.1.0):** Plotting from a worksheet automatically arranges the worksheet and new graph side by side without overlap. You can also toggle this layout anytime from the **Window** menu or the **Standard** toolbar split-view button.
- **Plot Details & Axes Dialogs:** Double-click any curve, spectrogram, or axis on the canvas (or click **Details…** at the bottom of the Inspector) for full modal property dialogs, and double-click titles, legends, or annotations for inline text editing.
- **Snug Graph Windows & Smooth Page Navigation:** New graph windows open sized snugly to their physical page aspect ratio. In `GUI 1.0.0`, mouse wheel over the canvas scrolls the page vertically, `Shift+Wheel` scrolls horizontally, and `Ctrl+Wheel` zooms canvas axes.
- **Multi-Sheet Workbooks:** Switch sheets via bottom tabs (`[Sheet1] [Sheet2] [+]`) or `Ctrl+PageUp` / `Ctrl+PageDown`.
- **Built-in Quick Guide (`F1`):** Opens the offline HTML guide (`manual/index.en.html` in English or `manual/index.html` in Japanese) anytime.
- **Optional Ribbon UI Mode:** Prefer the contextual 7-tab Ribbon (`Home`, `Plot`, `Materials`, `Analysis`, `Worksheet`, `Format & Export`, `Tools`) with `F11` Focus HUD and `Ctrl+K` Command Palette? Switch anytime via **View → UI Style → ToriGraph Ribbon** (or click the **UI** button on the Standard toolbar), or return to **`GUI 1.0.0`** via **View → UI Style → GUI 1.0.0**.

---

## 3. Your First Plot in Four Steps

### Step 1 — Import Data or Paste from Excel

- **Drag & Drop / File Open:** Drag an **Excel workbook (`.xlsx` / `.xlsm`)**, **CSV/TSV/TXT/DAT/ASC/TAB**, or instrument file (`.ras`, `.xy`, `.xye`, `.uxd`, `.chi`, `.mpt`, `.dta`) directly onto the window, or use **File → Import** (`Ctrl+K` for single ASCII in `GUI 1.0.0`).
- **Built-In Multi-Sheet Excel Importer (`.xlsx` / `.xlsm`):** Imports every sheet into a multi-sheet workbook without requiring Excel. Automatically detects 3-row headers (**Long Name**, **Units**, **Comments**), both Excel 1900 and 1904 date systems, `#` comment lines, and `#N/A` missing values. *(Legacy binary `.xls` and encrypted/password-protected Excel files are not supported.)*
- **Text Encoding Auto-Detection:** CSV/TSV/text files automatically detect **UTF-8**, **UTF-16**, and **Shift-JIS (CP932)**.
- **Clipboard Paste (`Ctrl+V`) & Mixed Text:** Paste cells directly from Excel; leading `#` lines are skipped and header rows map to Long Name and Units. Numeric columns (since `1.0.0+`, standard in `1.1.0`) also preserve sentinel strings such as `"BelowDL"` or `"<0.01"` in individual cells without forcing the whole column to `Text` mode.
- **Reload from Source:** When a linked CSV or Excel file changes on disk, reload the active worksheet via **File → Re-import from Source** (`Ctrl+4` in `GUI 1.0.0`).

### Step 2 — Check Column Roles, Metadata & Formulas

- New tables default to **`A, B, C`** column short names. Click or double-click the **Long Name**, **Units**, or `F(x)=` header rows (or press `Ctrl+Q` in `GUI 1.0.0` for **Set Column Values**) to set labels and formulas. Long Name and Units automatically populate axis titles and legends.
- **Cross-Table Formulas:** Reference columns in other tables with `col("SrcTbl/B")`, `col("SrcTbl/2")`, `tablecol("SrcTbl", "B")`, or `cell("SrcTbl/B", i)`. References automatically update if columns in the source table are inserted, moved, or deleted.
- Right-click any column header → **Set Column(s) As** → **X**, **Y**, **Y Error**, etc. By default, the leftmost column is **X** and remaining columns are **Y**.

### Step 3 — Create & Style the Graph

1. Select your X/Y columns (or leave no selection in `GUI 1.0.0` to choose curves in **Plot Setup**, which pre-checks `Y` columns and excludes `yErr`/`None`) and click **Plot → Line + Symbol** or **Scatter** (or use the **2D Graphs** toolbar).
2. Apply a **built-in Style Preset** with one click from the **Graph Inspector** or **Graph / Format** toolbar:

| Preset ID | Size & DPI | Fonts (Arial) | Intended Use |
|---|---|---|---|
| `isij_85mm` | 85 × 85 mm, 600 DPI | 11 / 10 / 9 pt (axis title / tick / legend) | Single-column journal figures (1 px box frame + 4/2 px inward ticks, ISIJ slash units `Label / Unit`) |
| `lab_slide_83mm` *(Recommended for slides)* | 83.3 × 83.3 mm, 600 DPI | 12.9 / 12.9 / 11.5 pt | Lab & conference slides; automatically placed at **140%** (= **18 pt** on slide) by **Send to PowerPoint (.pptx)…** and `to_pptx()` |
| `slide_28pt` *(Legacy)* | 185 × 185 mm, 300 DPI | 28 / 28 / 24 pt | Legacy full-scale 28 pt slide layout |
| `journal_2col_175mm` | 175 × 85 mm, 600 DPI | 11 / 10 / 9 pt | Double-column journal figures |

**Journal Defaults (introduced in `1.0.0+`, standard in `1.1.0`):**
- **1 px Box Frame & 4 px / 2 px Inward Ticks:** New 2D graphs use a crisp 4-sided 1 px box frame (`axesLineWidth = 1`, `drawBackbones = true`) with 4 px major and 2 px minor inward ticks.
- **Transparent Layer & Canvas Backgrounds:** New 2D layers default to transparent white (`QColor(255, 255, 255, 0)`) so figures composite cleanly over colored slide templates (zoom inset layers retain an opaque white canvas).
- **Non-Bold Arial & Data in Front:** Non-bold **Arial** is the default typography, **data points draw in front of axes** (`setDataInFront(true)`), and default curve colors use **ToriGraph Standard** (among **11 built-in curve palettes** plus **10 spectrogram colormaps** and **4 frame presets**).

### Step 4 — Export or Send to PowerPoint

- **Editable PowerPoint OLE:** Click **Edit → Copy for PowerPoint (Editable)** (`Ctrl+J` on a graph in `GUI 1.0.0`, or `Ctrl+Shift+O` in Ribbon UI) and paste into PowerPoint (`Ctrl+V`), or click **File → Send to PowerPoint (.pptx)…** to write/append a `.pptx` deck directly without opening PowerPoint. See [PowerPoint OLE Integration](powerpoint-ole.md).
- **Image & Vector Export:** Use **File → Export Graph** (`Ctrl+G` on a graph in `GUI 1.0.0`, `Ctrl+Shift+E` in Ribbon UI) for **PNG** (with optional transparency and custom DPI), **TIFF** (LZW), **PDF**, **SVG** (physical mm), and **Windows EMF**.
  > **Note:** **EPS / PostScript export is not supported in Qt 5 builds** (intentionally removed). Selecting `.eps` or `.ps` writes a vector **PDF** with a warning instead.

---

## 4. Settings Backup & Lab Defaults

- **Export / Import / Reset Settings:** Open **Edit → Export Settings… / Import Settings… / Reset Settings…** (or **Preferences / Tools**) to save all portable preferences to an `.ini` file, transfer them to another PC, or reset to defaults. Dock layout, startup scripting, and full resets take effect after restarting ToriGraph.
- **Lab-Wide Defaults (`torigraph-lab-defaults.ini`):** Place a `torigraph-lab-defaults.ini` file (using the same INI format, containing only the keys you want to standardize) in the same folder as `ToriGraph.exe`. Priority order at startup is:
  1. **User's own value** (never overwritten once customized)
  2. **Lab defaults** (`torigraph-lab-defaults.ini`)
  3. **Built-in default**

---

## 5. Checking for Updates (GitHub Releases Auto-Updater)

Click **Help → Check for Updates…** (or configure startup checks in **Preferences → Options → General → Updates**). The built-in updater:

1. Queries the GitHub Releases API over HTTPS (supporting Windows WinINET / PAC proxies) using a strict URL allow-list. Startup checks are automatically throttled to once per 24 hours.
2. Resolves the expected **SHA-256** digest from the GitHub release asset `digest` field or companion **`SHA256SUMS.txt`** / `.sha256` assets and enforces mandatory SHA-256 verification on the downloaded installer/archive.
3. Supports optional Authenticode verification (`AutoUpdate/RequireCodeSignature`, default `false` for community releases); when signature policy or unverified install blocks automatic staging, it displays the SHA-256 digest and opens the official GitHub Releases page.
4. Stages a hash-verified PowerShell replacement script that applies the update cleanly after ToriGraph closes and relaunches the app.

---

## Next Steps

- [PowerPoint OLE Integration & Zero-COM `.pptx`](powerpoint-ole.md)
- [Features & Analysis Reference](features-and-analysis.md)
- [Project Migration Guide (`.opju` / `.opj`)](origin-migration.md)
- [Troubleshooting & FAQ](troubleshooting.md)
- [CLI & Automation Reference](cli-and-automation.md)
- [Documentation Hub](README.md)

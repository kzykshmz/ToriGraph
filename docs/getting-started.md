# Getting Started with ToriGraph

**English** | [日本語](getting-started.ja.md)

[← Documentation Hub](README.md) · [Main README](../README.md)

Welcome to **ToriGraph** (v3.0.1). This guide walks you through installation, the main workspace layout, importing Excel/CSV/instrument data, creating publication-grade figures, exporting to PowerPoint, and managing settings and updates.

---

## 1. Installation (Windows)

Choose the installation method that fits your workflow:

| Option | Package / Entry Point | Key Highlights |
|---|---|---|
| **All-in-One Installer** *(Recommended)* | `ToriGraph-<ver>-win64-setup.exe` ([GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest)) | Built with Inno Setup 6. Installs per-user by default (**no administrator privileges required**). Bundles Qt 5, GSL, muParser, fit plugins, and full EN/JA UI; registers the `ToriGraph.Graph.1` Windows OLE server; installs the `torigraph` Python wheel offline into detected Python 3.8+ environments; associates `.sciprj` files; sets `TORIGRAPH_EXE` and user `PATH`. |
| **Portable ZIP** | `ToriGraph-<ver>-win64-portable.zip` | Extract anywhere and run `ToriGraph.exe` with no installer. To enable PowerPoint OLE double-click editing, run `scripts/register-ole.ps1 -Mode Install` once (see [PowerPoint OLE Integration](powerpoint-ole.md)). |
| **Source Build** | Git repository (`CMake` + MSVC / `vcpkg` or `.deps`) | Build from source with full C++ tests and optional legacy `.opj` import (`-DORIGIN_IMPORT=ON`). See [INSTALL.md](../INSTALL.md). |

> **First-launch SmartScreen note:** Because ToriGraph binaries are currently unsigned, Windows SmartScreen may show *"Windows protected your PC"* on first run. After verifying the download came from the official GitHub Releases page or your lab distribution, click **More info** → **Run anyway**.

---

## 2. Workspace & UI Tour

ToriGraph combines a contextual ribbon with an Origin-style non-modal inspector so common edits stay one click away:

- **Contextual Ribbon (7 Tabs):** `Home`, `Plot`, `Materials`, `Analysis`, `Worksheet`, `Format & Export`, and `Tools`.
- **Graph Inspector Dock (`Ctrl+Shift+I`):** Docked on the right with two panes:
  - **Object Manager** (top): Tree of `Page → Layer 1..N → Curves / Legend / Annotations` with live visibility checkboxes, line/symbol swatches, Z-order reordering, and one-click delete.
  - **4-Tab Live Property Inspector** (bottom):
    - **Overall** (Page & Layer properties, page dimensions, background, frame)
    - **Axis** (scales, tick labels, **Major Tick Length** and **Minor Tick Length** in `px`, reference lines)
    - **Curve** (curve, error bar, and spectrogram styling, fractional line widths, palettes/colormaps)
    - **Legend** (legend, text annotations, and title formatting)
- **Plot Details & Axes Dialogs:** Double-click any curve or axis on the canvas (or click **Details…** at the bottom of the Inspector) for full modal property dialogs.
- **Mini-Toolbar & Inline Canvas Text Editor:** Click an element on the canvas for quick context actions; double-click axis titles, graph titles, legends, or text labels to edit directly in place.
- **Command Palette (`Ctrl+K`):** Search and execute any command by name; unavailable commands are shown dimmed with the reason why.
- **2-Stage Focus HUD (`F11`):** Collapses the ribbon to maximize the graph canvas, with a slide-over **Worksheet** drawer on the top-left so you can edit source numbers side by side.
- **Built-in Quick Guide (`F1`):** Opens the offline HTML guide (`manual/index.en.html` in English or `manual/index.html` in Japanese) anytime.
- **Multi-Sheet Workbooks:** Switch sheets via bottom tabs (`[Sheet1] [Sheet2] [+]`) or `Ctrl+PageUp` / `Ctrl+PageDown`.
- **Python Automation Console:** Run Python scripts directly against the live session with `torigraph` pre-configured.

---

## 3. Your First Plot in Four Steps

### Step 1 — Import Data or Paste from Excel

ToriGraph accepts data in multiple ways:

- **Drag & Drop / File Open:** Drag an **Excel workbook (`.xlsx` / `.xlsm`)**, **CSV/TSV/TXT/DAT/ASC/TAB**, or instrument file (`.ras`, `.xy`, `.xye`, `.uxd`, `.chi`, `.mpt`, `.dta`) directly onto the window, or use **Home → Import** / **Open File…**.
- **Built-In Multi-Sheet Excel Importer (`.xlsx` / `.xlsm`):** Imports every sheet into a multi-sheet workbook without requiring Excel. It automatically detects 3-row headers (**Long Name**, **Units**, **Comments**), both Excel 1900 and 1904 date systems, `#` comment lines, and `#N/A` missing values. *(Note: legacy binary `.xls` and password-protected/encrypted Excel files are not supported.)*
- **Text Encoding Auto-Detection:** CSV/TSV/text files automatically detect **UTF-8**, **UTF-16**, and **Shift-JIS (CP932)**.
- **Clipboard Paste (`Ctrl+V`):** Copy cells in Excel and paste directly into a worksheet; leading `#` lines are skipped and 1st/2nd header rows are recognized as Long Name and Units.
- **Reload from Source:** When a linked CSV or Excel file changes on disk, update the active worksheet via **Worksheet → Re-import** (or table toolbar **Tools ▾ → Re-import from Source**).

### Step 2 — Check Column Roles & Metadata

- Click or double-click the **Long Name**, **Units**, or `F(x)=` header rows (or click **Col Props**) to set labels and formulas. Long Name and Units automatically populate axis titles and legends.
- Right-click any column header → **Set Column(s) As** → **X**, **Y**, **Y Error**, etc. By default, the leftmost column is **X** and remaining columns are **Y**.

### Step 3 — Create & Style the Graph

1. Select your X/Y columns (or leave default selection to plot all Y columns against X) and click **Plot → Line + Symbol** or **Scatter** (or use the worksheet QuickBar).
2. Apply a **built-in Style Preset** with one click from **Format & Export** or the top of the **Graph Inspector**:

| Preset ID | Size & DPI | Fonts (Arial) | Intended Use |
|---|---|---|---|
| `isij_85mm` | 85 × 85 mm, 600 DPI | 11 / 10 / 9 pt (axis title / tick / legend) | Single-column journal figures (box frame + inward ticks, ISIJ slash units `Label / Unit`) |
| `lab_slide_83mm` *(Recommended for slides)* | 83.3 × 83.3 mm, 600 DPI | 12.9 / 12.9 / 11.5 pt | Lab & conference slides; automatically placed at **140%** (= **18 pt** on slide) by **Send to PowerPoint** and `to_pptx()` |
| `slide_28pt` *(Legacy)* | 185 × 185 mm, 300 DPI | 28 / 28 / 24 pt | Legacy full-scale 28 pt slide layout |
| `journal_2col_175mm` | 175 × 85 mm, 600 DPI | 11 / 10 / 9 pt | Double-column journal figures |

**v3.0.1 Visual Defaults:**
- New graphs use **transparent layer and canvas backgrounds** (0% opacity white), making figures look clean over colored slide templates.
- **Data points are drawn in front of axes** (`setDataInFront(true)`).
- Default font is **Arial**, default curve palette is **ToriGraph Standard** (among **11 built-in curve palettes**), plus **10 spectrogram colormaps** and **4 frame presets** (*Box Frame (Inward Ticks)*, *Box Frame (Plain Top/Right)*, *Open L-Frame*, *Zero-Crossed Axes*).

### Step 4 — Export or Send to PowerPoint

- **Editable PowerPoint OLE:** Click **Home** / **Format & Export → Copy for PowerPoint** (`Ctrl+C`) and paste into PowerPoint (`Ctrl+V`), or click **Format & Export → Send to PowerPoint** to write/append a `.pptx` deck directly without opening PowerPoint. See [PowerPoint OLE Integration](powerpoint-ole.md).
- **Image & Vector Export:** Use **Format & Export → Export** (or **File → Export Graph**) for **PNG** (with optional transparency and custom DPI), **TIFF** (LZW), **PDF**, **SVG** (physical mm), and **Windows EMF**.
  > **Note:** **EPS / PostScript export is not supported in Qt 5 builds** (intentionally removed). Selecting `.eps` or `.ps` prompts and writes a vector **PDF** instead.

---

## 4. Settings Backup & Lab Defaults

- **Export / Import / Reset Settings:** Open **Edit → Export Settings… / Import Settings… / Reset Settings…** (also under **Tools → Settings File ▾**) to save all portable preferences to an `.ini` file, transfer them to another PC, or reset to defaults. Import of dock positions/startup scripting and full resets take effect after restarting ToriGraph.
- **Lab-Wide Defaults (`torigraph-lab-defaults.ini`):** Place a `torigraph-lab-defaults.ini` file (using the same INI format, containing only the keys you want to standardize) in the same folder as `ToriGraph.exe`. Priority order at startup is:
  1. **User's own value** (never overwritten once customized)
  2. **Lab defaults** (`torigraph-lab-defaults.ini`)
  3. **Built-in default**

---

## 5. Checking for Updates

Click **Help → Check for Updates…** (or **Tools → Check for Updates**) to check GitHub Releases. The built-in updater:

1. Queries the GitHub Releases API over HTTPS (supporting Windows WinINET / PAC proxies) using a strict URL allow-list.
2. Enforces mandatory **SHA-256** checksum verification on downloaded assets.
3. Checks **Windows Authenticode** (`WinVerifyTrust`); if a build is unsigned and automatic installation is blocked or declined, it displays the SHA-256 checksum and links directly to GitHub Releases for manual download.
4. For eligible packages, stages a PowerShell replacement script that applies the update cleanly after ToriGraph closes and relaunches the app.

---

## Next Steps

- [PowerPoint OLE Integration & Zero-COM `.pptx`](powerpoint-ole.md)
- [Migrating from Origin / OriginPro](origin-migration.md)
- [Troubleshooting & FAQ](troubleshooting.md)
- [Python Automation SDK (`torigraph`)](../python/README.en.md)
- [Documentation Hub](README.md)

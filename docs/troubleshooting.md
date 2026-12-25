# Troubleshooting & FAQ (v1.1.0)

**English** | [日本語](troubleshooting.ja.md)

[← Documentation Hub](README.md) · [Getting Started](getting-started.md) · [PowerPoint OLE](powerpoint-ole.md) · [Project Migration](origin-migration.md)

Use the quick triage table below to jump straight to the issue you are seeing in **ToriGraph 1.1.0 (`GUI 1.0.0`)**.

| Symptom | Likely Cause | Jump To |
|---|---|---|
| *"Windows protected your PC"* on install/launch | Unsigned binary triggers SmartScreen | [§1 SmartScreen & Auto-Updater](#1-smartscreen-auto-updater--sha-256-verification) |
| Auto-updater cannot verify hash or falls back to GitHub | Missing digest, `RequireCodeSignature` enabled, or proxy | [§1 SmartScreen & Auto-Updater](#1-smartscreen-auto-updater--sha-256-verification) |
| Double-clicking graph in PowerPoint does nothing / opens wrong exe | Missing or shadowed `HKCU` / `HKLM` OLE registration | [§2 PowerPoint OLE & `.pptx` Errors](#2-powerpoint-ole--pptx-errors) |
| `to_pptx()` rejects template or falls back to static image | Strict OOXML format or 128 MB / 256 MB OLE limits | [§2 PowerPoint OLE & `.pptx` Errors](#2-powerpoint-ole--pptx-errors) |
| Python `tg.launch()` cannot find `ToriGraph.exe` or warns | Unset `TORIGRAPH_EXE` or mismatched SDK version | [§3 Python SDK Discovery & Version Warnings](#3-python-sdk-discovery--version-warnings) |
| Garbled Japanese/CJK text in CSV or `.opju` | Encoding mismatch (Shift-JIS / CP932 / GBK / UTF-8) | [§4 Text Encoding, CSV & `.opju` Garbling](#4-text-encoding-csv--opju-garbling) |
| `.xls` fails to open, pasted table lands in one column, or `"BelowDL"` text | Unsupported `.xls`, non-tab delimiter, or mixed text | [§5 Excel Import, Clipboard Paste & Mixed Text](#5-excel-import-clipboard-paste--mixed-text) |
| Blurry UI, tiny fonts, or blank OpenGL 3D canvas on HiDPI | GPU driver OpenGL issue or Windows DPI scaling | [§6 HiDPI & OpenGL 3D Rendering](#6-hidpi--opengl-3d-rendering) |
| Wheel scrolls instead of zooming, `Ctrl+J` vs `Ctrl+Shift+O`, EPS exports PDF | `GUI 1.0.0` canvas wheel/shortcut rules, Qt5 EPS removal, cloud lock | [§7 UI Modes, Shortcuts, Plotting & Saving](#7-ui-modes-shortcuts-plotting--saving) |
| `log()` base change, datetime `0.375` d offset, or `1.0.0` style defaults | `1.0.0` migration notes (`FormulaLogBase=10`, journal defaults) | [§8 `1.0.0` Migration & Numerical Behavior Notes](#8-100-migration--numerical-behavior-notes) |

---

## 1. SmartScreen, Auto-Updater & SHA-256 Verification

### Windows shows *"Windows protected your PC"* (SmartScreen)
- **Cause:** Released ToriGraph binaries are currently unsigned with a paid Authenticode certificate, so Microsoft SmartScreen warns on first download/execution.
- **Fix:** Confirm the installer or portable ZIP came from the official [GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest) page, verify its SHA-256 against the release's `SHA256SUMS.txt` (e.g., via PowerShell `Get-FileHash ToriGraph-1.1.0-win64-setup.exe -Algorithm SHA256`), then click **More info** → **Run anyway**. Never bypass SmartScreen for files from unknown sources.

### Auto-updater opens GitHub Releases or reports a verification fallback
- **How it works:** **Help → Check for Updates…** (and **Preferences → Options → General → Updates**) queries the GitHub Releases API over HTTPS using a strict URL allow-list and Windows WinINET / PAC proxy settings. Startup checks are automatically throttled to once per 24 hours.
- **Mandatory SHA-256 check:** The updater automatically resolves the expected SHA-256 digest from the GitHub release asset `digest` field or companion **`SHA256SUMS.txt`** / `.sha256` assets and verifies the downloaded package before staging a PowerShell replacement script.
- **If an update falls back to manual download:**
  1. If a release lacks a published SHA-256 digest (and `AutoUpdate/AllowUnverifiedInstall` is `false`, the safe default), or if `AutoUpdate/RequireCodeSignature` was explicitly set to `true` by your organization, ToriGraph refuses automatic staging and opens the official GitHub Releases page.
  2. If behind an authenticated proxy that blocks GitHub API calls, download the installer and `SHA256SUMS.txt` directly in your browser and verify the hash manually.

---

## 2. PowerPoint OLE & `.pptx` Errors

### Double-clicking an embedded graph in PowerPoint does not open ToriGraph
- **Cause:**
  1. Using a **Portable ZIP** build that was never registered.
  2. A development or secondary build launched without `TORIGRAPH_NO_OLE_REGISTER=1` overwrote `HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}`.
  3. A stale all-users (`HKLM`) registration is shadowed by or disagrees with per-user (`HKCU`) keys, or `Qt5Core.dll` is missing beside the registered `.exe`.
- **Fix:**
  1. Click **Help → Repair PowerPoint Link (OLE Registration)…** inside ToriGraph (or use Start Menu **ToriGraph → Re-register OLE Server**).
  2. Close and reopen PowerPoint completely, then double-click the graph again.
  3. Or run the PowerShell helper from the ToriGraph directory:
     ```powershell
     powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect
     powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install
     ```
  4. If `Inspect` shows a conflicting all-users `HKLM` server from an old install, uninstall the old all-users entry in Windows Settings (requires admin rights). For dev builds/tests, always keep `TORIGRAPH_NO_OLE_REGISTER=1` set.

### `to_pptx()` raises a `Strict OOXML` error
- **Cause:** The template `.pptx` was saved in *Strict Open XML Presentation* format, which uses Strict OOXML XML namespaces unsupported by `python-pptx` and ToriGraph.
- **Fix:** Open the template in Microsoft PowerPoint and choose **File → Save As → PowerPoint Presentation (`.pptx`)** (standard OOXML, not *Strict Open XML*).

### Embedded graph became a static picture (or downgraded to `GraphOnly`)
- **Cause:** PowerPoint enforces a **128 MB** limit per OLE2 stream and a **< 256 MB** total limit on an OLE2 compound file (`.bin`).
- **Fix:** Keep `embed_scope="graph"` (the default) instead of `"project"`, or trim unused large columns/datasets before embedding.

---

## 3. Python SDK Discovery & Version Warnings

### `tg.launch()` cannot find `ToriGraph.exe`
`_discover_torigraph_executable()` searches in this exact order:
1. Explicit `exe_path=...` argument passed to `tg.launch()` / `connect_or_launch()`
2. Environment variable `TORIGRAPH_EXE`
3. Repository build folders (`build/scidavis/Release/ToriGraph.exe`, `build/scidavis/ToriGraph.exe`, etc.)
4. `PATH` lookup (`shutil.which` for `ToriGraph.exe`, `ToriGraph`, `scidavis.exe`, `scidavis`)
5. Windows registry (`HKCU` then `HKLM` `Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}\LocalServer32\ServerExecutable`)
6. Standard Windows install directories (`%LOCALAPPDATA%\Programs\ToriGraph\ToriGraph.exe`, `%ProgramFiles%\ToriGraph\ToriGraph.exe`)

- **Fix:** Set `TORIGRAPH_EXE` to the full path of `ToriGraph.exe`, or pass `tg.launch(exe_path=r"C:\path\to\ToriGraph.exe")`.

### `ToriGraphVersionWarning` appears on connect/launch
- **Cause:** The installed `torigraph` Python package version does not match the running `ToriGraph.exe` version (for example, `1.1.0` vs an older wheel).
- **Fix:** Reinstall the SDK bundled with your ToriGraph version (e.g., `scripts/install-python-sdk.ps1` or `pip install -e ./python`), or pass `check_version=False` if you intentionally want to silence the warning across compatible versions.

---

## 4. Text Encoding, CSV & `.opju` Garbling

### Japanese / non-ASCII text in CSV/TSV/TXT is garbled
- **Cause:** ToriGraph auto-detects **UTF-8**, **UTF-16**, and **Shift-JIS (CP932)**. Files in rarer encodings or ambiguous short headers may be misclassified.
- **Fix:** Re-save the file as **UTF-8 (with or without BOM)** or specify the encoding in the ASCII import dialog.

### Garbled labels after importing an `.opju` file
- **Cause:** Legacy CPYUA-format `.opju` files store 8-bit text using a Windows codepage rather than UTF-16/UTF-8. While `ImportOPJU` auto-detects UTF-8, **Shift-JIS (CP932)**, **Windows-1252**, **GBK (936)**, **EUC-KR (949)**, and **Big5 (950)**, mixed or very short strings can occasionally guess wrong.
- **Fix:** Re-save as a modern Unicode ZIP `.opju` if possible, or invoke `ImportOPJU::importFile(..., codePage)` with the explicit Windows codepage (e.g. `932` for Japanese Shift-JIS).

### Japanese text is not drawn in BIZ UDPGothic (PCs without BIZ UDPGothic)
- **Default:** the Japanese UI draws Latin text in Arial and kana / kanji in **BIZ UDPGothic**. Japanese text in graphs (axis titles, legends, ...) also uses BIZ UDPGothic as the substitute of Arial, Times New Roman and the other Latin faces. Japanese Windows 10/11 ship BIZ UDPGothic.
- **Without BIZ UDPGothic:** when the font is not found at start-up, the UI and graphs stay in Arial and Windows draws kana / kanji with its own substitute (usually Yu Gothic UI). Everything works, but three things differ:
  - Japanese and Latin glyphs come from different faces and text widths change slightly, so buttons and axis titles do not fit exactly as on a PC with BIZ UDPGothic.
  - In exported PDFs, 日 and 力 may be recorded as the Kangxi radicals U+2F47 / U+2F12 (from the Yu Gothic UI mapping), so a text search in the PDF can miss them.
  - The glyphs look different, so export figures for papers on a PC that has BIZ UDPGothic.
- **Fix (if you can install fonts):** add the **Japanese Supplemental Fonts** under Windows Settings → Time & language → Language & region → Japanese → Language options, or install BIZ UDPGothic (SIL Open Font License, Google Fonts `ofl/bizudpgothic`), then restart ToriGraph.
- **If you cannot install it:** ToriGraph keeps working. To get consistent glyphs, pick an installed Japanese face (Yu Gothic UI, Meiryo UI, ...) explicitly for the UI / worksheet in Preferences (Settings → Preferences on the ribbon) and for the axis titles and legends of graphs. ToriGraph never replaces a face the user picked.
- **Development / testing:** start ToriGraph with the environment variable `TORIGRAPH_NO_JA_UI_FONT=1` to get the no-BIZ-UDPGothic behaviour on a PC that has the font. GitHub Actions Windows runners lack BIZ UDPGothic, so CI installs it from a pinned google/fonts commit with `scripts/ci-install-biz-udpgothic.ps1` before the tests (the job fails if the font does not show up).

---

## 5. Excel Import, Clipboard Paste & Mixed Text

### `.xls` or password-protected Excel files fail to open
- **Cause:** The built-in importer supports **`.xlsx`** and **`.xlsm`** only. Legacy binary `.xls` and encrypted/password-protected workbooks are unsupported.
- **Fix:** Open the workbook in Excel (or LibreOffice Calc), remove any workbook password, and save as **`.xlsx`**.

### Pasted data landed in one column or split unexpectedly
- **Cause:** Clipboard paste expects **tab-delimited** columns (standard Excel copy format). Space- or comma-separated text copied from an editor will not split on commas.
- **Fix:** Save the text as `.csv` and import via **File → Import** (`Ctrl+K` in `GUI 1.0.0`) or drag and drop, or convert delimiters to tabs before pasting.

### Typing `"BelowDL"` or `"ND"` in a numeric column
- **Behavior in `1.0.0`:** When a column already contains numbers, entering a non-numeric string in individual cells keeps the column in **`Numeric`** mode and preserves the string (`_tg_mixed_texts`) across sorting, row insert/delete, undo/redo, and `.sciprj` saves. Non-numeric cells are simply skipped during numerical plotting and curve fitting.

---

## 6. HiDPI & OpenGL 3D Rendering

### Blurry canvas, oversized/tiny text, or blank/glitched 3D plots on Windows
- **Cause:** Multi-monitor mixed DPI scaling or buggy GPU OpenGL drivers affecting `QwtPlot3D` widgets.
- **Fix:** Set one or both environment variables before launching `ToriGraph.exe`:
  ```powershell
  # Force software OpenGL rendering (recommended for headless/VM/RDP/unstable GPU drivers)
  $env:QT_OPENGL = "software"

  # Lock Qt font DPI to 96 when Windows scaling produces mismatched text sizes
  $env:QT_FONT_DPI = "96"
  ```

---

## 7. UI Modes, Shortcuts, Plotting & Saving

### Mouse wheel scrolls the graph window instead of zooming axes
- **Cause:** In **`GUI 1.0.0`** (the default UI style), plain mouse wheel scrolls the graph page vertically and `Shift+Wheel` scrolls horizontally.
- **Fix:** Hold **`Ctrl+Wheel`** over the graph canvas to zoom axes, or use `Ctrl+M` / `Ctrl+I` (`Ctrl+W` fits the whole page).

### `Ctrl+Shift+O` opened Color Manager instead of Copy for PowerPoint
- **Cause:** In **`GUI 1.0.0`**, **Copy for PowerPoint (Editable)** uses **`Ctrl+J`** on an active graph (while `Ctrl+Shift+O` opens Color Manager and `Ctrl+Alt+O` copies a static Page Image). In **Ribbon UI**, `Ctrl+Shift+O` is Copy for PowerPoint.
- **Fix:** Use **Edit → Copy for PowerPoint (Editable)**, click the **Graph** toolbar icon, or press `Ctrl+J` in `GUI 1.0.0`.

### Stuck in Zoom, Data Reader, or Draw mode
- **Fix:** Press `Esc`, press `2` (Pointer in `GUI 1.0.0`), or click **Mode: …** in the bottom status bar.

### Clicking Plot does nothing
- **Cause:** No column has the **X** role, no column has the **Y** role, or the worksheet is empty.
- **Fix:** Right-click a column header → **Set Column(s) As → X** / **Y**, then plot again.

### EPS / PostScript export outputs a PDF instead
- **Cause:** **EPS / PostScript export is intentionally removed in Qt 5 builds.**
- **Fix:** Use **PDF** or **SVG** for lossless vector output (or **EMF** on Windows).

### Saving project fails in OneDrive / Dropbox folder
- **Cause:** Cloud sync clients temporarily lock `.sciprj` files during upload.
- **Fix:** Wait a few seconds and retry, or use **File → Save Project As…** to save to a local directory first.

### Resetting corrupted preferences or overriding lab defaults
- **Fix:** Click **Edit → Reset Settings…** and **restart ToriGraph** (your `.sciprj` project and data files are untouched).
- If `torigraph-lab-defaults.ini` sits next to `ToriGraph.exe`, it seeds unset keys at startup with priority **user's own value > lab defaults > built-in default**.

---

## 8. `1.0.0` Migration & Numerical Behavior Notes

These intentional updates affect compatibility and numerical comparisons when upgrading to **ToriGraph 1.0.0+ (`GUI 1.0.0`)**:

1. **Default UI Style (`GUI 1.0.0`):**
   - Clean installs launch in **`GUI 1.0.0`** (classic menus + 4-edge toolbars + left dock side rail). Switch anytime via **View → UI Style** (`--ui-style torigraph` / `gui_1_0_0`, or `app.set_ui_style(..., persist=False)` for non-persistent previewing).
2. **`1.0.0` Journal Graph Defaults:**
   - New 2D graphs default to a **1 px box frame**, **4 px major / 2 px minor inward ticks**, **transparent layer/canvas backgrounds**, **non-bold Arial**, **data points drawn in front of axes**, and **snug graph windows**. Legacy projects keep their saved appearance.
3. **One-Time `UserFunctions` `log()` Migration (`FormulaLogBase=10`):**
   - In ToriGraph `1.0.0+`, `log(x)` is base-10 and `ln(x)` is natural logarithm. On first launch, ToriGraph migrates legacy saved `UserFunctions` formulas from `log(` to `ln(` once and records `FormulaLogBase=10` so any new base-10 `log(` formulas you define afterward are never rewritten.
4. **Date/Time ↔ Number Conversion (`0.375` day / 9-hour difference in JST):**
   - Conversion between Datetime and Numeric columns (and reading datetime columns numerically in `F(x)=`) uses wall-clock **`1970-01-01 00:00`** without timezone offsets (e.g., `2024-03-01 00:00` → `19783`). Older versions used local timezone epoch (`19782.625` in JST). If reconverting legacy numeric serials from JST, add `0.375` first.
5. **Histogram Curve X Coordinates (Bin Center):**
   - Histogram curve points use the **bin center** rather than bin left-edge (shifting curve fits and `graph.get_info` X bounds right by half a bin width while keeping visual bar positions unchanged).
6. **Headless & Batch Sessions Do Not Persist Settings:**
   - Running `ToriGraph.exe --headless`, `tg.launch(headless=True)`, or batch sessions never writes changes to user settings (language, UI style, recent projects, default graph styling).

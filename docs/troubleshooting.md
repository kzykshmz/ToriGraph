# Troubleshooting & FAQ

[← Documentation Hub](README.md) · [Getting Started](getting-started.md) · [PowerPoint OLE](powerpoint-ole.md) · [Origin Migration](origin-migration.md)

Use the quick triage table below to jump straight to the issue you are seeing.

| Symptom | Likely Cause | Jump To |
|---|---|---|
| *"Windows protected your PC"* on install/launch | Unsigned binary triggers SmartScreen | [§1 SmartScreen & Auto-Updater](#1-smartscreen--unsigned-auto-updater-fallback) |
| Auto-updater opens GitHub instead of self-updating | Unsigned build or signature policy fallback | [§1 SmartScreen & Auto-Updater](#1-smartscreen--unsigned-auto-updater-fallback) |
| Double-clicking graph in PowerPoint does nothing / opens wrong exe | Missing or shadowed `HKCU` / `HKLM` OLE registration | [§2 PowerPoint OLE & `.pptx` Errors](#2-powerpoint-ole--pptx-errors) |
| `to_pptx()` rejects template or falls back to static image | Strict OOXML format or 128 MB / 256 MB OLE limits | [§2 PowerPoint OLE & `.pptx` Errors](#2-powerpoint-ole--pptx-errors) |
| Python `tg.launch()` cannot find `ToriGraph.exe` or warns | Unset `TORIGRAPH_EXE` or mismatched SDK version | [§3 Python SDK Discovery & Version Warnings](#3-python-sdk-discovery--version-warnings) |
| Garbled Japanese/CJK text in CSV or `.opju` | Encoding mismatch (Shift-JIS / CP932 / GBK / UTF-8) | [§4 Text Encoding, CSV & `.opju` Garbling](#4-text-encoding-csv--opju-garbling) |
| `.xls` fails to open or pasted table lands in one column | Unsupported legacy `.xls` or non-tab delimiter | [§5 Excel Import & Clipboard Paste](#5-excel-import--clipboard-paste) |
| Blurry UI, tiny fonts, or blank OpenGL canvas on HiDPI | GPU driver OpenGL issue or Windows DPI scaling | [§6 HiDPI & Graphics Rendering](#6-hidpi--graphics-rendering) |
| Stuck in Zoom/Reader, Plot does nothing, EPS exports PDF, save fails | Active tool mode, missing X/Y role, Qt5 EPS removal, cloud lock | [§7 UI Modes, Plotting, Saving & Settings](#7-ui-modes-plotting-saving--settings) |
| Datetime numbers off by 9 h (`0.375` d) or histogram X shifted | v3.0.1 timezone-free epoch / bin-center X / headless rules | [§8 Compatibility & Numerical Behavior Notes](#8-compatibility--numerical-behavior-notes) |

---

## 1. SmartScreen & Unsigned Auto-Updater Fallback

### Windows shows *"Windows protected your PC"* (SmartScreen)
- **Cause:** Released ToriGraph binaries are not signed with a paid Authenticode certificate, so Microsoft SmartScreen warns on first download/execution.
- **Fix:** Confirm the installer or archive came from the official [GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest) page or your lab's trusted share, then click **More info** → **Run anyway**. Never bypass SmartScreen for files from unknown sources.

### Auto-updater shows *"Manual Update Required (Unsigned Package)"*
- **Cause:** **Help → Check for Updates…** verifies the GitHub Releases URL against its allow-list, checks the mandatory **SHA-256** checksum, and runs Windows Authenticode verification (`WinVerifyTrust`). When an unsigned package is blocked by signature policy (or when the user declines an unsigned auto-install prompt), ToriGraph intentionally disables automatic PowerShell replacement for safety.
- **Fix:** Copy or compare the displayed **SHA-256** hash, click **Open Release Page**, download the verified installer from GitHub Releases, and run it manually.
- **Corporate / Lab Proxy:** The updater uses Windows WinINET / PAC proxy settings automatically. If behind an authenticated proxy that blocks API calls, download the latest release directly in your browser.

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
- **Cause:** The installed `torigraph` Python package version does not match the running `ToriGraph.exe` version.
- **Fix:** Reinstall the SDK bundled with your ToriGraph version (e.g., `scripts/install-python-sdk.ps1` or `pip install -e ./python`), or pass `check_version=False` if you intentionally want to silence the warning across compatible versions.

---

## 4. Text Encoding, CSV & `.opju` Garbling

### Japanese / non-ASCII text in CSV/TSV/TXT is garbled
- **Cause:** ToriGraph auto-detects **UTF-8**, **UTF-16**, and **Shift-JIS (CP932)**. Files in rarer encodings or ambiguous short headers may be misclassified.
- **Fix:** Re-save the file as **UTF-8 (with or without BOM)** or specify the encoding in the ASCII import dialog.

### Garbled labels after importing an Origin `.opju` file
- **Cause:** Legacy CPYUA-format `.opju` files store 8-bit text using a Windows codepage rather than UTF-16/UTF-8. While `ImportOPJU` auto-detects UTF-8, **Shift-JIS (CP932)**, **Windows-1252**, **GBK (936)**, **EUC-KR (949)**, and **Big5 (950)**, mixed or very short strings can occasionally guess wrong.
- **Fix:** Open and re-save the `.opju` in a modern Unicode Origin release (ZIP `.opju`), or invoke `ImportOPJU::importFile(..., codePage)` with the explicit Windows codepage (e.g. `932` for Japanese Shift-JIS).

---

## 5. Excel Import & Clipboard Paste

### `.xls` or password-protected Excel files fail to open
- **Cause:** The built-in importer supports **`.xlsx`** and **`.xlsm`** only. Legacy binary `.xls` and encrypted/password-protected workbooks are unsupported.
- **Fix:** Open the workbook in Excel (or LibreOffice Calc), remove any workbook password, and save as **`.xlsx`**.

### Pasted data landed in one column or split unexpectedly
- **Cause:** Clipboard paste expects **tab-delimited** columns (standard Excel copy format). Space- or comma-separated text copied from an editor will not split on commas.
- **Fix:** Save the text as `.csv` and import via **Home → Import** (or drag and drop), or convert delimiters to tabs before pasting.

---

## 6. HiDPI & Graphics Rendering

### Blurry canvas, oversized/tiny text, or blank/glitched 3D plots on Windows
- **Cause:** Multi-monitor mixed DPI scaling or buggy GPU OpenGL drivers.
- **Fix:** Set one or both environment variables before launching `ToriGraph.exe`:
  ```powershell
  # Force software OpenGL rendering (recommended for headless/VM/unstable GPU drivers)
  $env:QT_OPENGL = "software"

  # Lock Qt font DPI to 96 when Windows scaling produces mismatched text sizes
  $env:QT_FONT_DPI = "96"
  ```

---

## 7. UI Modes, Plotting, Saving & Settings

### Stuck in Zoom, Data Reader, or Draw mode
- **Fix:** Press `Esc`, click **Mode: …** in the bottom status bar, or click **Plot → Pointer**.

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
- **Fix:** Click **Edit → Reset Settings…** (or **Tools → Settings File ▾ → Reset Settings**), then **restart ToriGraph** (your `.sciprj` project and data files are untouched).
- Note that if `torigraph-lab-defaults.ini` sits next to `ToriGraph.exe`, it seeds unset keys at startup with priority **user's own value > lab defaults > built-in default**.

---

## 8. Compatibility & Numerical Behavior Notes

These intentional v3.0.0 / v3.0.1 behavior updates affect numerical comparisons with older SciDAVis/ToriGraph versions:

1. **Date/Time ↔ Number Conversion (`0.375` day / 9-hour difference in JST):**
   - **Now:** Conversion between Datetime and Numeric columns (and reading datetime columns numerically in `F(x)=`) uses wall-clock **`1970-01-01 00:00`** without timezone offsets. For example, `2024-03-01 00:00` converts to **`19783`** (`0` = `1970-01-01 00:00`).
   - **Legacy behavior:** Previously used the PC's local timezone epoch, so on a JST (`UTC+9`) machine `2024-03-01 00:00` converted to **`19782.625`** (`0.375` days smaller).
   - **Migration:** Existing cell values inside saved projects are unchanged when opened. If you saved a column converted from datetime to number in an older version and want to convert it back to datetime now, add **`0.375`** (for JST) first or reconvert from the original datetime column.
2. **Histogram Curve X Coordinates (Bin Center):**
   - **Now:** Histogram curve data points use the **bin center** rather than the bin left-edge. Bar positions, visual appearance, and axis ranges are unchanged, but curve fits (e.g., Gaussian center), `graph.get_info` (`x_min` / `x_max`), exported curve data, and Data Reader readouts shift right by half a bin width.
3. **Headless & Batch Sessions Do Not Persist Settings:**
   - Running `ToriGraph.exe --headless`, `tg.launch(headless=True)`, or batch sessions never writes changes to user settings (language, recent projects, default graph styling). `tg.launch(language="ja")` applies only for that session.
4. **v3.0.1 Visual & Geometry Defaults:**
   - New graphs default to **transparent layer/canvas backgrounds**, **data points drawn in front of axes** (`setDataInFront(true)`), and **frame-based** Plot Details position/size geometry. Legacy projects without the data-in-front flag open with it disabled to preserve their original appearance.

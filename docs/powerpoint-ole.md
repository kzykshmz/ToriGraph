# PowerPoint OLE Integration & Zero-COM `.pptx` Guide

[← Documentation Hub](README.md) · [Getting Started](getting-started.md) · [Troubleshooting](troubleshooting.md)

ToriGraph embeds live, editable vector graphs into Microsoft PowerPoint (`.pptx`) slides using Windows OLE (`ToriGraph.Graph.1`). Unlike static PNG/EMF exports, an embedded graph keeps its source data and project state inside the slide so you can double-click it later in PowerPoint to re-open and edit it directly in ToriGraph.

---

## 1. Architecture Overview

```mermaid
flowchart LR
    subgraph ToriGraph["ToriGraph (GUI or Headless)"]
        G["Graph Window + Data Tables"]
    end

    G -->|"Path 1: Copy for PowerPoint (Ctrl+C)"| CB["Clipboard: Embed Source + EMF + DIB + PNG"]
    CB -->|"Ctrl+V in PowerPoint"| PPT["PowerPoint Slide (.pptx)"]

    G -->|"Path 2: GUI Send to PowerPoint..."| Z1["Zero-COM PptxExport (OpenXML + Win32 CFB)"]
    Z1 --> PPT

    G -->|"Path 3: Python SDK to_pptx()"| Z2["Zero-COM python-pptx + StgCreateDocfile"]
    Z2 --> PPT

    PPT -->|"Double-click OLE object"| COM["Windows COM Lookup (ToriGraph.Graph.1)"]
    COM -->|"Launches ToriGraph.exe -Embedding"| EDIT["In-place / Window Re-edit -> Save & Close updates slide"]
```

### OLE Server Identity & Payload Structure

| Property | Value / Behavior |
|---|---|
| **COM CLSID** | `{8E6B9541-3C74-4D28-A915-7D84E5A12001}` |
| **ProgID** | `ToriGraph.Graph.1` (legacy alias `SciDAVis.Graph.1` is also registered) |
| **Activation Command** | `"<path-to>\ToriGraph.exe" -Embedding` |
| **Embedded Stream Scope** | `GraphOnly` (default: active graph + its plotted tables/matrices) or `WholeProject` (entire project + results log) |
| **Slide Preview** | Vector **Windows EMF** (rendered cleanly at any zoom level in PowerPoint) |

> **Default `GraphOnly` vs `WholeProject`:** Embedding only the active graph keeps `.pptx` file sizes small and avoids hitting PowerPoint's OLE limits. To include the entire project in GUI clipboard copies, toggle **Edit → Embed Whole Project in PowerPoint Copies**.

---

## 2. Three Ways to Put Graphs into PowerPoint

| Method | Best For | Touches Clipboard? | Launches `POWERPNT.EXE`? | Key Features |
|---|---|---|---|---|
| **1. Copy for PowerPoint** | Ad-hoc pasting into an open slide | Yes (`Embed Source` + EMF + DIB + PNG) | No (you paste manually) | `Ctrl+C` on active graph → `Ctrl+V` in PowerPoint |
| **2. GUI "Send to PowerPoint…"** | Batch-building or appending a deck from GUI | No | No (**Zero-COM**) | `1 / 2 / 3 / 4 / 6` per slide, `16:9` or `4:3`, `lab_slide_83mm` 140% scale, append or replace |
| **3. Python SDK `to_pptx()`** | Reproducible scripts, CI reports, AI agents | No | No (**Zero-COM**) | Idempotent `alt_text` updates, named placeholder replacement, custom `box` in cm |

### Method 1: Copy for PowerPoint (Clipboard)

1. Click a 2D or 3D graph window in ToriGraph.
2. Click **Home → Copy for PowerPoint** or **Format & Export → Copy for PowerPoint** (or press `Ctrl+C` while the graph is active).
3. ToriGraph places an `Embed Source` OLE2 compound object together with **EMF**, **DIB**, and **PNG** fallback formats on the clipboard.
4. Switch to PowerPoint and press `Ctrl+V`.

### Method 2: GUI "Send to PowerPoint…" (Zero-COM)

1. Open **Format & Export → Send to PowerPoint** (or **File → Send to PowerPoint…**).
2. Choose target graphs: **Active graph**, **All graphs**, or **Selected graphs**.
3. Configure layout:
   - **Graphs per slide:** `1`, `2 (side by side)`, `3 (1 x 3)`, `4 (2 x 2)`, or `6 (2 x 3)`
   - **Slide size:** **Widescreen 16:9** (`33.9 × 19.1 cm`) or **Standard 4:3** (`25.4 × 19.1 cm`) *(when appending to an existing file, the existing presentation's slide dimensions are kept)*
   - **Scale / Preset:** Graphs styled with `lab_slide_83mm` (**Lab Slide (18pt)**) automatically paste at **140%**, rendering text at **18 pt** on the slide.
4. Choose an output `.pptx` path. If the file already exists, choose **Add Slides at End** or **Replace File**.

### Method 3: Python SDK `to_pptx()` (Zero-COM)

`app.to_pptx()` and `g.to_pptx()` build or update `.pptx` decks using `python-pptx` and Win32 `ole32.dll` (`StgCreateDocfile`) with **zero COM process activation** (`POWERPNT.EXE` is never launched or terminated, and the Windows clipboard is never touched).

```bash
pip install python-pptx
```

```python
import torigraph as tg

with tg.launch(headless=True) as app:
    # ... create g1, g2 ...
    # Create a new 16:9 deck with 2 graphs per slide; lab_slide_83mm auto-scales to 140% (18 pt)
    app.to_pptx(
        "weekly_report.pptx",
        [g1, g2],
        per_slide=2,
        widescreen=True,
        preset="lab_slide_83mm",
        overwrite=True,
    )

    # Idempotent in-place update: matches alt_text="torigraph:<graph_name>"
    # and preserves manual Z-order, position, and size on the slide
    app.to_pptx("weekly_report.pptx", [g1, g2], deck="weekly_report.pptx", replace=True, overwrite=True)

    # Replace a named shape/placeholder on slide 2
    app.to_pptx("out.pptx", [g1], deck="template.pptx", replace=[(2, "Picture 3")], overwrite=True)

    # Place a single graph at explicit coordinates in cm: (left_cm, top_cm, width_cm)
    g1.to_pptx("single_slide.pptx", box=(2.5, 3.0, 14.0), overwrite=True)
```

Key `to_pptx()` options:
- **`per_slide`:** `1`, `2`, `3`, `4`, or `6`.
- **`widescreen`:** `True` for 16:9 (`33.867 × 19.05 cm`), `False` for 4:3 (`25.4 × 19.05 cm`).
- **`preset="lab_slide_83mm"`:** Applies the `83.3 × 83.3 mm`, `12.9 pt` Arial preset and automatically places at **140%** scale (= **18 pt** on slide) unless an explicit `scale` or 3/4-element `box` overrides width.
- **`replace=True` (with `deck=`):** Performs idempotent updates by matching `alt_text="torigraph:<name>"` on existing shapes, preserving manual Z-order, position, and size edits you made in PowerPoint.
- **`replace=[(slide_num, "Shape Name"), ...]`:** Replaces named shapes or placeholders inside an existing template `.pptx`.
- **`box=(left, top, width)` or `(left, top, width, height)`:** Explicit placement in **centimeters**.
- **`embed_scope` & `allow_whole_project`:** Defaults to `embed_scope="graph"`. Set `embed_scope="project"` to embed the entire project; if per-graph extraction fails, `ToriGraphError` is raised unless `allow_whole_project=True`.

---

## 3. Guardrails & File Format Limits

Both the GUI exporter and Python `to_pptx()` enforce PowerPoint's structural limits automatically:

| Limit / Constraint | Behavior |
|---|---|
| **Strict OOXML (`.pptx`)** | **Unsupported.** PowerPoint presentations saved in *Strict Open XML Presentation* format use Strict OOXML namespaces that `python-pptx` / ToriGraph reject with a clear error. Re-save the template in PowerPoint as standard **PowerPoint Presentation (`.pptx`)**. |
| **128 MB OLE Stream Limit** | PowerPoint rejects single OLE2 streams ≥ 128 MB. If `WholeProject` exceeds 128 MB, ToriGraph automatically downgrades the embed scope to `GraphOnly`. If `GraphOnly` still exceeds 128 MB, ToriGraph falls back to placing a static EMF picture with a warning. |
| **256 MB OLE2 CFB Limit** | An OLE2 compound container cannot exceed 256 MB total. Combined payloads above 256 MB automatically downgrade from `WholeProject` → `GraphOnly` or fall back to a static EMF picture. |

---

## 4. Re-Editing Embedded Graphs

1. Double-click any embedded ToriGraph object on a slide in PowerPoint.
2. Windows COM launches `"ToriGraph.exe" -Embedding` in the background (or connects to the registered server).
3. Edit curves, axis ranges, labels, or underlying worksheet numbers in ToriGraph.
4. Close the ToriGraph embedding window (or choose **Update** / save and close); PowerPoint refreshes the vector EMF preview while keeping your slide dimensions intact.

---

## 5. OLE Registration, Repair & Dev Isolation

### Normal Users & Portable Builds

- The Inno Setup installer registers `ToriGraph.Graph.1` and `SciDAVis.Graph.1` under `HKCU\Software\Classes` automatically (no admin rights needed).
- If double-clicking a graph in PowerPoint fails to launch ToriGraph (for example, after moving a Portable ZIP folder or running a dev build):
  1. In ToriGraph, click **Help → Repair PowerPoint Link (OLE Registration)…** (or run the Start Menu shortcut **ToriGraph → Re-register OLE Server**).
  2. Close and reopen PowerPoint, then double-click the graph again.

### PowerShell Registration Script (`scripts/register-ole.ps1`)

```powershell
# Inspect HKCU and HKLM registrations and verify Qt5Core.dll alongside ToriGraph.exe
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect

# Register per-user OLE server (auto-discovers ToriGraph.exe or pass -ExePath)
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install

# Remove per-user HKCU OLE keys
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Uninstall
```

### `HKCU` vs `HKLM` Shadowing

If an older all-users installation wrote keys under `HKLM\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}`, Windows gives `HKCU\Software\Classes` precedence for the current user. Run `scripts/register-ole.ps1 -Mode Inspect` to see both `HKCU` and `HKLM` targets. To remove a stale `HKLM` entry completely, uninstall the system-wide installation via Windows Settings (requires administrator rights).

### Safe Development & Testing (`TORIGRAPH_NO_OLE_REGISTER=1`)

When building or running automated tests, keep `TORIGRAPH_NO_OLE_REGISTER=1` set in your environment (`scripts/dev.ps1` and `CMakePresets.json` set this automatically). This prevents test runs from overwriting your user's production `ToriGraph.Graph.1` registry entry.

# Getting started

**English** | [日本語](getting-started.ja.md)

From installation to saving your first graph. Written for people who have not used ToriGraph before.

[← Documentation](README.md) · [Settings cheat sheet](cheatsheet.md) · [Troubleshooting](troubleshooting.md)

- [1. Install](#1-install)
- [2. The window](#2-the-window)
- [3. Make your first graph](#3-make-your-first-graph)
- [4. Carry your settings over](#4-carry-your-settings-over)
- [5. Update](#5-update)

## 1. Install

Download one of these from [GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest). ToriGraph runs on Windows 10 / 11 (64-bit).

| | Installer (recommended) | Portable ZIP |
|---|---|---|
| File | `ToriGraph-<version>-win64-setup.exe` | `ToriGraph-<version>-win64-portable.zip` |
| How to use | run it and follow the steps | unzip it anywhere and open `ToriGraph.exe` |
| Administrator rights | not needed (installs for your account only) | not needed |
| PowerPoint link | set up for you | run **Help → Repair PowerPoint Link (OLE Registration)...** once |
| Opens `.sciprj` files | yes | no |
| Python SDK | installed too if you have Python 3.8 or later | follow [Python SDK](../python/README.en.md) |

**If Windows says "Windows protected your PC"**, that is because the files are not signed. Check that you got the file from GitHub Releases, then click **More info → Run anyway**. You can compare the file with `SHA256SUMS.txt` on the same page.

To build from source, see [INSTALL](../INSTALL.md).

## 2. The window

![ToriGraph window](../screenshots/torigraph_en.png)

| Where | What it is for | Show or hide |
|---|---|---|
| Top | menus and the Standard, Column and Format toolbars | |
| Tabs on the left edge | Project Explorer / Results Log / Command Window | `Alt+1` / `Alt+2` / `Alt+3` |
| Right | **Object Manager**: pick a part of the graph in the upper half, change it in the lower half (Overall, Axis, Curve, Legend) | `Alt+8` |
| Bottom | **2D Graphs** toolbar: choose the graph type | |
| Very bottom | count, sum, mean and SD of the selected cells, and the current tool | |

- Switch between English and Japanese with **Preferences → Language**.
- If you prefer a ribbon, choose **Preferences → UI Style → ToriGraph UI (Ribbon)**. This documentation describes the standard interface (GUI 1.0.0).
- `F1` opens the offline guide. `F11` opens the Learning Center, which has sample data.

## 3. Make your first graph

### Step 1: load data

Use any of these:

- drop a file onto the window
- copy a range in Excel, select the top-left cell of the worksheet and press `Ctrl+V`
- choose **File → Import** (`Ctrl+K` for text files)

| Can be read | Notes |
|---|---|
| Excel (`.xlsx` / `.xlsm`) | all sheets; Excel itself is not needed. `.xls` and password-protected files cannot be read |
| Text (`.csv` `.tsv` `.txt` `.dat` and others) | the separator and the encoding (UTF-8, UTF-16, Shift-JIS) are detected |
| Instrument data (`.ras` `.xy` `.xye` `.uxd` `.chi` `.mpt` `.dta`) | a `.uxd` file with counts only must state the start angle and the step |
| `.opju` / `.opj` | see [Project migration](origin-migration.md) |

If the first row holds names (Long Name) and the second row units, they are used for the axis titles and the legend. A third row of text becomes the comments. If the source file changes, press `Ctrl+4` to read it again.

### Step 2: choose X and Y

The leftmost column is X and the others are Y. If the leftmost column holds text, such as sample names, and two or more columns of numbers follow, the next column is X. To change this, right-click a column header and choose X, Y, Y Error and so on under **Set Column(s) As**.

To calculate a column, press `Ctrl+Q` and type a formula, for example `col("A") * 1000`.

### Step 3: plot

Select the Y columns and click a type (Scatter, Line + Symbol and so on) on the **2D Graphs** toolbar at the bottom. The table and the graph are placed side by side.

A new graph gets the preset `isij_85mm` for one-column figures (85 mm square, Arial, inward ticks).

### Step 4: change how it looks

- **On the graph**: click the tick numbers, an axis title, the legend or the frame to open a small editor.
- **In one place**: use the **Axis**, **Curve** and **Legend** tabs of the Object Manager on the right.
- **All at once**: choose a preset on the **Overall** tab and apply it. For slides use `lab_slide_83mm`.
- **In detail**: double-click a curve or an axis to open its dialog.

The [cheat sheet](cheatsheet.md) explains every item with an example.

### Step 5: save or paste

| To do this | Do |
|---|---|
| Save an image or PDF | `Ctrl+G` (PNG, TIFF, PDF, SVG, EMF) |
| Paste into an open slide | `Ctrl+J`, then `Ctrl+V` in PowerPoint |
| Create a new `.pptx` | **File → Send to PowerPoint...** |
| Save your work | `Ctrl+S` (`.sciprj`) |

Double-click a graph in PowerPoint to edit it in ToriGraph. See the [PowerPoint guide](powerpoint-ole.md).

## 4. Carry your settings over

- **To another PC**: use "Export Settings" and "Import Settings" under **Preferences → Settings File**. Most settings change at once; the positions of the panels change at the next start.
- **For a whole lab**: put `torigraph-lab-defaults.ini` next to `ToriGraph.exe`. [Section 11 of the cheat sheet](cheatsheet.md#11-settings-file-and-lab-defaults) shows how to write it.

## 5. Update

**Help → Check for Updates...** looks for a newer version on GitHub. The downloaded file is checked with SHA-256 and is not applied if it does not match.

To check at startup, turn it on in **Preferences → Options...**, "General → Application" (it is off by default).

## Read next

- [Settings cheat sheet](cheatsheet.md)
- [Features and analysis](features-and-analysis.md)
- [Python SDK](../python/README.en.md)

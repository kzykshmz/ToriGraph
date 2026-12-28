# PowerPoint guide

**English** | [日本語](powerpoint-ole.ja.md)

How to put a graph into PowerPoint and edit it later with a double-click. For people who make slides and reports.

[← Documentation](README.md) · [Settings cheat sheet](cheatsheet.md#7-powerpoint) · [Troubleshooting](troubleshooting.md#powerpoint)

- [1. Which way to use](#1-which-way-to-use)
- [2. Paste into an open slide](#2-paste-into-an-open-slide)
- [3. Make a pptx from the menu](#3-make-a-pptx-from-the-menu)
- [4. Make a pptx from Python](#4-make-a-pptx-from-python)
- [5. Edit it later](#5-edit-it-later)
- [6. If a double-click does not open it](#6-if-a-double-click-does-not-open-it)
- [7. Limits](#7-limits)

## 1. Which way to use

| Way | Good for |
|---|---|
| `Ctrl+J`, then `Ctrl+V` | pasting one graph at a time into an open slide |
| **File → Send to PowerPoint...** | turning several graphs into slides |
| `to_pptx()` in Python | making the same report again and again, or placing graphs exactly |

In all three cases you get an editable graph, not a picture. The last two do not start PowerPoint.

**For readable text on slides**, use the preset `lab_slide_83mm`. The 83.3 mm graph is placed at 140 %, which makes it 11.7 cm wide with 18 pt text.

## 2. Paste into an open slide

1. Click the graph to select it.
2. Press `Ctrl+J` (menu: **Edit → Copy for PowerPoint (Editable)**).
3. Press `Ctrl+V` on the slide in PowerPoint.

In the ribbon interface the key is `Ctrl+Shift+O`. To paste a picture instead, copy with `Ctrl+Alt+O`.

`Ctrl+V` pastes the graph at its own size. For a graph with `lab_slide_83mm`, scale it to 140 % in PowerPoint afterwards.

## 3. Make a pptx from the menu

1. Open **File → Send to PowerPoint...**.
2. Choose the graphs (active, all, or selected).
3. Choose the graphs per slide (1, 2, 3, 4, 6), the slide size and the scale.
4. Choose where to save. If you pick an existing file, you can add slides at the end or replace the file.

Graphs with `lab_slide_83mm` get 140 % automatically. With 3 or more graphs on one 16:9 slide they do not fit at that size and are shrunk to about 118 % (3 graphs) or 95 % (4 or 6 graphs), so the text is smaller than 18 pt. When you add to an existing file, its slide size is kept.

## 4. Make a pptx from Python

You need `pip install python-pptx`.

```python
import torigraph as tg

with tg.launch() as app:
    t = app.create_table({"x": [0, 1, 2, 3], "a": [0, 1, 4, 9], "b": [0, 1, 8, 27]})
    g1 = app.plot_xy(t, "x", ["a"], xlabel="Time (h)", ylabel="Depth (mm)")
    g2 = app.plot_xy(t, "x", ["b"], xlabel="Time (h)", ylabel="Volume (mL)")

    # two graphs on one slide
    app.to_pptx("report.pptx", [g1, g2], per_slide=2,
                preset="lab_slide_83mm", overwrite=True)

    # change a graph and replace it where it is
    g1.set_curve_style(0, color="#D55E00")
    app.to_pptx("report.pptx", [g1, g2], deck="report.pptx",
                replace=True, overwrite=True)

    # position and width in cm (left, top, width)
    g1.to_pptx("single.pptx", box=(2.5, 3.0, 14.0), overwrite=True)
```

- `replace=True` finds the place where the graph of the same name was put before and replaces it. The position, size and stacking order you set in PowerPoint are kept. If the graph is in the file several times, each mention of it in `graphs` updates one copy, in slide order; a warning names the copies left over.
- To replace a picture in a template, give the slide number and the shape name, for example `replace=[(2, "Picture 3")]`.
- The other arguments are in the [cheat sheet](cheatsheet.md#7-powerpoint).

## 5. Edit it later

1. Double-click the graph in PowerPoint. ToriGraph opens.
2. Change the curves, the axes, the numbers in the table and so on.
3. Close the window. The graph on the slide is updated; its position and size stay the same.

**Before you give the file to someone**: the pasted graph contains the data of the tables it was drawn from. If you do not want to hand over the data, paste a picture instead.
If you turn on **Edit → Embed Whole Project in PowerPoint Copies**, all other tables and graphs are included too (it is off by default).

## 6. If a double-click does not open it

1. In ToriGraph, run **Help → Repair PowerPoint Link (OLE Registration)...**.
2. Close PowerPoint, open it again and double-click once more.

The portable version needs this after you unzip it and after you move its folder. Editing needs ToriGraph on that PC. A PC without ToriGraph can still show and print the graph.

You can check the registration from the ToriGraph folder:

```powershell
# show the state
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect
# register / remove
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Uninstall
```

If an old version was installed for all users, its registration may remain. Remove the old version in Windows under "Settings → Apps".

## 7. Limits

| Case | What happens | What to do |
|---|---|---|
| The template is a "Strict Open XML Presentation" | an error | save it as a normal `.pptx` in PowerPoint |
| The embedded data is large (128 MB or more) | only the graph and its tables are embedded; if that is still too large, a picture is placed and a warning is shown | remove rows and columns you do not use |

How it works inside is described in [Architecture](architecture.md).

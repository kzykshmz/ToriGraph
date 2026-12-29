# Settings cheat sheet

**English** | [日本語](cheatsheet.ja.md)

What each setting means, its default, and an example value, on one page. The GUI place and the Python argument are shown side by side, so it works for both.

[← Documentation](README.md) · [Getting started](getting-started.md) · [Troubleshooting](troubleshooting.md)

| I want to… | Go to |
|---|---|
| choose a look for a paper or a slide | [1. Style presets](#1-style-presets) |
| change axis ranges, ticks or units | [2. Axes and ticks](#2-axes-and-ticks) |
| change lines, symbols or colours | [3. Lines, symbols and colours](#3-lines-symbols-and-colours) |
| add a legend, notes or reference lines | [4. Legend and annotations](#4-legend-and-annotations) |
| set the page size or arrange panels | [5. Page and layout](#5-page-and-layout) |
| save an image or a PDF | [6. Export](#6-export) |
| put a graph into PowerPoint | [7. PowerPoint](#7-powerpoint) |
| choose fit weights and options | [8. Fitting](#8-fitting) |
| look up launch options or variables | [9. Launch options](#9-launch-options) / [10. Environment variables](#10-environment-variables) |
| share settings within a lab | [11. Settings file and lab defaults](#11-settings-file-and-lab-defaults) |
| look up a shortcut | [12. Shortcuts](#12-shortcuts) |
| copy a working example | [13. Recipes](#13-recipes) |

**How to read the tables**

- `g` is a graph (what `app.plot_xy(...)` returns). `app` is the connection (what `tg.launch()` returns).
- A default of "—" means "left as it is unless you give a value".
- "Inspector" is the lower half of the **Object Manager** (`Alt+8`), on the right of the window when a graph is selected. It has four tabs: **Overall, Axis, Curve, Legend**.

## 1. Style presets

A preset sets the size, the fonts and the line widths together. All of them use Arial, a 1 px box frame, inward ticks (4 px major, 2 px minor) and no legend frame.

| ID | Name in the GUI | Page (mm) | dpi | Font pt (axis title / ticks / legend) | Line / symbol (px) | Use it for |
|---|---|---|---|---|---|---|
| `isij_85mm` | ISIJ 1-Column | 85 × 85 | 600 | 11 / 10 / 9 | 2 / 7 | one-column figures in a paper |
| `journal_2col_175mm` | Journal 2-Column | 175 × 85 | 600 | 11 / 10 / 9 | 2 / 7 | two-column figures in a paper |
| `lab_slide_83mm` | Lab Slide | 83.3 × 83.3 | 600 | 12.9 / 12.9 / 11.5 | 2 / 7 | slides; pasted at 140 % it is 11.7 cm wide with 18 pt text |
| `slide_28pt` | Large Slide | 185 × 185 | 300 | 28 / 28 / 24 | 3 / 12 | one large graph on a slide |

- The two paper presets rewrite an axis title such as `Stress (MPa)` as `Stress / MPa`. Brackets that do not hold a unit, as in `Yield (theoretical)`, stay.
- **A graph that you plot from a worksheet or a matrix in the GUI gets `isij_85mm` automatically. A graph made from Python does not.** Empty new graphs, pie, ternary and polar plots, the scatter matrix and most graphs made by an analysis keep a page in pixels. The page of a graph made from Python is 640 × 640 px with fresh settings, and otherwise the size used last in the GUI. Call `g.apply_style_preset(...)` in Python so that the size is always the same.

| To do this | GUI | Python |
|---|---|---|
| Apply a preset | Inspector **Overall**: choose it in the list, then **Apply** | `g.apply_style_preset("isij_85mm")` |
| Apply it to several graphs | **Format → Apply Style Preset to Multiple Graphs...** | repeat in a `for` loop |
| Change the preset for new graphs | Preset manager, **Preset applied to new graphs** ("None" is possible) | — |
| Make your own preset | Preset manager, **From Current Graph** | `app.save_style_preset("my80", "80 mm", page_width_mm=80, page_height_mm=80)` |
| List the presets | Preset manager | `app.list_style_presets()` |

Open the preset manager with **Format → Style Presets → Manage Style Presets...**.

## 2. Axes and ticks

In the GUI use the **Axis** tab of the inspector, or **Format → Axes...**. In Python these are arguments of `g.set_axis("x", ...)`. The axis is `"x"`, `"y"`, `"top"` or `"right"`.

| Item (GUI) | Meaning | Python argument | Default / choices | Example |
|---|---|---|---|---|
| Min / Max | axis range | `lim` (or `min`, `max`) | — | `lim=(0, 5)` |
| Step | distance between major ticks; 0 = automatic in the GUI | `step` | — | `step=1` |
| Minor Ticks | number of minor ticks between two major ticks | `minor_ticks` | — | `minor_ticks=1` |
| Scale | linear or logarithmic | `scale` | `"linear"`, `"log10"` | `scale="log10"` |
| Reverse Axis | large values on the left (bottom) | `inverted` | — | `inverted=True` |
| Axis Title | axis title; write the unit like `(MPa)` | `title` | — | `title="Stress, σ (MPa)"` |
| Unit Format | how the unit is written | `unit_format` | `"paren"` → `(MPa)`, `"slash"` → `/ MPa`, `"bracket"` → `[MPa]` | `unit_format="slash"` |
| Axis Title Size | size of the title | `title_font_size` | — (from the preset) | `title_font_size=11` |
| Tick Numbers | size of the tick numbers | `numbers_font_size` | — (from the preset) | `numbers_font_size=10` |
| Format | number format of the ticks; "Engineering" (GUI only) shows 1500 as 1.5k | `tick_format` | `"auto"`, `"f"` (decimal), `"e"` (exponent), `"superscript"` (10ⁿ) | `tick_format="superscript"` |
| Precision | number of digits; without it, they follow the ticks | `precision` | — | `tick_format="f", precision=2` |
| Tick Labels | show the numbers or not | `show_labels` | — | `show_labels=False` |
| Ticks | inward or not | `ticks_inward` | — | `ticks_inward=True` |
| Angle (dialog) | rotation of the labels in degrees | `label_rotation` | category names on the X axis are turned by -35° or -90° when they would overlap; an angle you set is kept, also by presets | `label_rotation=45`; `0` keeps the names level |
| Categories | text instead of numbers | `categories` | — | `categories=["A", "B", "C"]` |

| Other axis settings | GUI | Python (defaults) |
|---|---|---|
| Leave out a middle range | Inspector **Axis**, "Axis Break" | `g.set_axis_break("x", start=1.5, end=2.5, position_pct=50)` |
| Grid lines | **Format → Grid ...** | `g.set_grid(x_major=True, y_major=True)` (all `False`) |
| Shape of the frame | **Format → Frame Presets** | `g.apply_frame_preset("box_inward")`; also `box_plain`, `open_l`, `zero_crossed` and others |
| Draw a curve on the right Y axis | Inspector **Curve**, "Plot on Right-Y" | `g.add_curve(t, "Rate", right_axis=True)`; not possible while a colour bar is on the right |

## 3. Lines, symbols and colours

In the GUI use the **Curve** tab of the inspector. In Python use `g.set_curve_style(0, ...)`; the first argument is the curve number (from 0) or its name.

| Item (GUI) | Meaning | Python argument | Choices | Example |
|---|---|---|---|---|
| Color | colour of line and symbol | `color` | `#RRGGBB` or a colour name | `color="#D55E00"` |
| Line Width | thickness of the line | `lw` (`line_width`) | number | `lw=1.5` |
| Line Style | solid, dashed and so on | `ls` (`line_style`) | `"-"`, `"--"`, `":"`, `"-."`, `"none"` | `ls="--"` |
| Shape | symbol shape | `marker` (`symbol_style`) | `"o"` circle, `"s"` square, `"^"` `"v"` `"<"` `">"` triangles, `"D"` diamond, `"x"`, `"+"`, `"*"`, `"h"`, `"none"` | `marker="o"` |
| Symbol Size | size of the symbol | `ms` (`symbol_size`) | number | `ms=7` |
| Hollow Symbol | white inside | `symbol_hollow` | `True` / `False` | `symbol_hollow=True` |
| Symbol Skip | draw every n-th symbol | `symbol_skip` | integer | `symbol_skip=10` |
| Opacity | opacity of the curve | `alpha` | 0 to 1, or 0 to 255 | `alpha=0.5` |

`color`, `lw`, `ls`, `marker`, `ms` and `symbol_skip` can also be given directly to `app.plot_xy(...)` and `g.add_curve(...)`. In `plot_xy` they apply to every curve of the call.

| Change all curves at once | GUI | Python |
|---|---|---|
| Colours and symbols together | Inspector **Curve**, "Group Series Style Scheme" | `g.apply_series_scheme("okabe_ito")`; also `bw_hollow_filled`, `blue_red_hollow`, `muted_categorical`, `cool_to_warm`, `viridis`, `origin_classic` |
| Colours only | **Format → Apply Color Palette** | `g.apply_palette("okabe_ito")`; also `"ISIJ Monochrome"`, `"Nature NPG"`, `"Viridis"` and others |
| Shift curves vertically | **Graph → Waterfall / Stack Offset...** | `g.set_stack_offsets(y_offset_pct=15)` (in %); fits and analyses still use the original data |
| Colours of contours and heat maps | Inspector **Curve**, "Color Scale & Contours" | `g.set_colorbar(palette="viridis", log=True)`; range with `z_min`, `z_max` or one of them; `palette` is `viridis`, `plasma`, `inferno`, `magma`, `cividis`, `jet`, `coolwarm`, `bwr` or `grayscale` |

## 4. Legend and annotations

| To do this | GUI | Python | Default / choices |
|---|---|---|---|
| Place the legend | Inspector **Legend**, "1-Click Legend Placement" | `g.set_legend(position="top_left")` | `auto`, `avoid_data`, `top_right`, `top_left`, `bottom_right`, `bottom_left`, `top_center`, `bottom_center`, `outside_right` (may widen the page) |
| Keep it off the data | same tab, "Place in Empty Space" | `g.auto_place_legend()` | |
| Columns, size, frame | Inspector **Legend** | `g.set_legend(columns=2, font_size=9, frame=False)` | |
| Hide the legend | same tab, clear "Show Legend" | `g.set_legend(visible=False)` | |
| Add text | **Insert → Add Text** (`6`) | `g.add_text("annealed", x=1.0, y=300)` | `font_size=11`, `angle=0` (degrees, counterclockwise), `frame=0`; `x`, `y` are the axis values of the top left corner |
| Draw an arrow | **Insert → Draw Arrow** | `g.add_arrow(1, 100, 2, 300)` | `width=1.0`, `end_arrow=True`, `start_arrow=False` |
| Reference line | Inspector **Axis**, "Reference Lines" | `g.add_reference_line(235, orientation="horizontal", label="YS")` | `style` is `solid`, `dash` (default), `dot` or `dashdot` |
| Shade a band | — | `g.add_shaded_band([0, 4], [200, 200], [260, 260])` | `color="#1E66B8"`, `alpha=55` (0 to 255) |
| Error bars | **Insert → Add Error Bars...** | `g.add_error_bars("SD")` | the column must be numeric; `direction="y"` (or `"x"`) |
| Error band | **Insert → Add Error Band...** | `g.add_error_band(0, "SD")` | `alpha=64` (0 to 255) |
| (a), (b) labels | Inspector **Overall**, "Panel Labels" | `g.set_panel_labels()` | `placement` is `outside_top_left` (default) or `inside_top_left` |

### Superscripts, subscripts, italics and Greek letters

| You want | In an axis title | In any text (title, legend, note, label) |
|---|---|---|
| s⁻¹, m<sup>1/2</sup> | `s^{-1}`, `m^{1/2}` | `s<sup>-1</sup>` |
| H₂O | `H_{2}O` | `H<sub>2</sub>O` |
| *T* in italics | `<i>T</i>` | `<i>T</i>` |
| σ, ε, ° | type the character | type the character |

- Put the braces in. `H_2O` without them lowers "2O".
- The tags also work in a column name, and from there in the legend: `t.set_meta("y", long_name="H<sub>2</sub>O")`.
- In the window, double-click the text. The bar above it has buttons for italics, X², X₂ and Greek letters.

## 5. Page and layout

| To do this | GUI | Python | Default / choices |
|---|---|---|---|
| Set the page size | **Format → Page Setup...** | `g.set_page_size(85, 60, unit="mm", dpi=600)` | `unit` is `mm` (default), `cm`, `inch` or `px`; `dpi=300` |
| Set the size of the frame around the plot | Inspector **Overall**, "Plot Frame Size (at 100%)" | `g.set_page_size(85, 60, frame_width=50, frame_height=35)` | in mm, 5 to 1000; drawn smaller if the page has no room for the labels |
| Fix the aspect ratio | **Format → Graph Aspect Ratio** | `g.set_aspect_ratio(1.0)` | 1.0 = square; kept when axes or the legend change, with a smaller frame if needed |
| Fix margins and overlaps | **Graph → Automatic Layout** | `g.auto_layout()` | `dry_run=True` only reports. An axis range that you set stays if it shows any data |
| Add a panel | **Graph → New Layer (Axes)** | `g.add_layer()` | |
| Arrange panels | **Graph → Arrange Layers...** | `g.arrange_layers(1, 2)` (1 row, 2 columns) | `share_x=True`: one X range per column; `share_y=True`: one Y range per row; the range then stays as it is when the data changes |
| Merge separate graphs | **Graph → Merge Graph Windows...** | `app.merge_graphs(["Graph1", "Graph2"], cols=2)` | `rows` or `cols` alone is enough |
| Add a zoomed inset | **Graph → New Layer (Axes)** | `g.add_inset(x_min=1, x_max=2, y_min=200, y_max=420)` | `rel_x=0.55`, `rel_y=0.10`, `rel_w=0.38`, `rel_h=0.38` (fractions of the page) |

## 6. Export

In the GUI use **File → Export Graph → Current...** (`Ctrl+G` with a graph selected). In Python use `g.export("fig1.png", dpi=600)`. The file extension decides the format.

| Format | Good for | GUI | Python |
|---|---|---|---|
| PNG | slides, Word, web | yes | `.png` |
| TIFF | journal submission (lossless) | yes | `.tif`, `.tiff` |
| PDF | papers, LaTeX (sharp at any size) | yes | `.pdf` |
| SVG | finishing in Inkscape or Illustrator | yes | `.svg` |
| EMF | Word and PowerPoint on Windows | yes | `.emf` |
| JPEG, BMP | only when someone asks for it | — | `.jpg`, `.bmp` |

EPS and PS cannot be written. If you ask Python for `.eps` you get a PDF named `fig1.eps.pdf` and a warning in the return value.

| Item (GUI) | Meaning | Python argument | Default / range |
|---|---|---|---|
| Export DPI | resolution of the image | `dpi` | 600 in the GUI; in Python the page DPI of the graph (300 with fresh settings, 600 after a 600 dpi preset such as `isij_85mm`); 72 to 2400 in the GUI, 36 to 2400 in Python |
| Transparent background | drop the white background | `transparent` | off |

**Image size in pixels** is width in mm ÷ 25.4 × dpi. 85 mm at 600 dpi gives about 2008 px, 175 mm at 600 dpi about 4134 px. An image can have at most 200 million pixels: a page of 185 × 185 mm can be saved with up to 1941 dpi. If the limit is passed, the message names the highest possible dpi.

**3D graphs** use 72 to 600 dpi and at most 3200 px on the longer side. If that is less than you asked for, the result has a `warning`.

**Fine heat maps** are saved in full detail, so PDF, SVG and EMF files can have several MB.

## 7. PowerPoint

A pasted graph opens in ToriGraph for editing when you double-click it. The steps are in the [PowerPoint guide](powerpoint-ole.md).

| Way | GUI | Python |
|---|---|---|
| Paste into an open slide | select the graph, `Ctrl+J`, then `Ctrl+V` in PowerPoint | `g.copy_ole()` |
| Create or extend a `.pptx` | **File → Send to PowerPoint...** | `app.to_pptx("report.pptx", [g])` (the name must end in `.pptx`) |

Options of `to_pptx` (in Python you need `pip install python-pptx`):

| Item (GUI) | Meaning | Python argument | Default / choices | Example |
|---|---|---|---|---|
| Graphs per slide | graphs on one slide | `per_slide` | `1`; also `2`, `3`, `4`, `6` | `per_slide=2` |
| Slide size | 16:9 or 4:3 | `widescreen` | `True` (16:9) | `widescreen=False` |
| Paste at | size relative to the graph's own size | `scale` | none (fit the cell); graphs with `lab_slide_83mm` use 140 % (3 or more graphs per slide are shrunk to fit) | `scale=1.4` |
| — | preset applied before export | `preset` | none | `preset="lab_slide_83mm"` |
| — | position and width in cm | `box` | none; `(left, top, width)` or `(left, top, width, height)` | `box=(2.5, 3.0, 14.0)` |
| — | existing file to start from | `deck` | none (new file) | `deck="template.pptx"` |
| — | slide number to place on (from 1) | `slide` | none (new slide) | `slide=2` |
| — | replace the same graph placed earlier | `replace` | none; `True` or `[(2, "Picture 3")]` | `replace=True` |
| — | overwrite a file of the same name | `overwrite` | `False` | `overwrite=True` |
| — | slide titles | `titles` | none | `titles=["Tensile test"]` |
| Embed Whole Project in PowerPoint Copies (**Edit** menu, for copying) | how much data to embed | `embed_scope` | `"graph"` (the graph and its tables) or `"project"` | `embed_scope="graph"` |

## 8. Fitting

In the GUI use **Analysis → Nonlinear Curve Fit...** (`Ctrl+Y`) and **Analysis → Fitting**. In Python use `app.fit_linear`, `app.fit_polynomial` and `app.fit_nonlinear`.

| Item | Meaning | Python argument | Default / choices | Example |
|---|---|---|---|---|
| Target | which curve to fit | `graph`, `curve` | first curve of the active graph | `graph=g, curve=0` |
| Function | name of a built-in model | `model` | `"Gauss"`, `"Lorentz"`, `"Boltzmann"`, `"Arrhenius"`, `"Hollomon"` and others; list them with `app.list_fit_models()` | `model="Gauss"` |
| Your own formula | a formula in `x` | `formula`, `param_names` | — | `formula="a*x+b", param_names=["a", "b"]` |
| Initial values | starting point | `init_params` | automatic | `init_params={"xc": 2}` |
| Bounds | lower and upper limits | `bounds` | none | `bounds={"xc": [1, 4]}` |
| Fixed | parameters that stay constant | `fixed` | none | `fixed=["y0"]` |
| Order | order of the polynomial | `order` | `2` | `app.fit_polynomial(3, graph=g)` |
| Equation | write the equation on the graph (polynomial) | `show_legend` | `False` | `show_legend=True` |
| X range | points to use (linear and nonlinear fit); one limit is enough | `x_min`, `x_max` | all | `x_min=0.1, x_max=0.5` |
| Weighting | weight of each point (see below) | `weighting` | `"instrumental"` with error bars, otherwise `"none"` | `weighting="none"` |
| Weight column | column with weights or errors; give `weighting` as well | `weight_col` | none | `weighting="instrumental", weight_col="SD"` |
| Scale Errors | multiply the standard errors by √(χ²/DoF) | `scale_errors` | on without weights, off with weights | `scale_errors=True` |

| `weighting` | Name in the GUI | Weight |
|---|---|---|
| `"none"` | No Weighting | the same for all points |
| `"instrumental"` | Instrumental (Associated Y Error) | 1/σ²; σ comes from the error bars or `weight_col` |
| `"dataset"` | Instrumental (Arbitrary Column) | 1/σ²; needs `weight_col` |
| `"statistical"` | Statistical | 1/\|Y\|; a point with Y = 0 gets the weight of the smallest other \|Y\| |
| `"proportional"` | Proportional | 1/Y²; a point with Y = 0 is left out, and `r["notes"]` says so |
| `"variance"` | Variance | 1/s²; pass s² as `weight_col` |
| `"direct"` | Direct Weighting | the column itself; needs `weight_col` |

The result is a dictionary: `r["r2"]`, `r["slope"]`, `r["slope_se"]` for a line, `r["params"]` and `r["errors"]` for polynomial and nonlinear fits. `r["weighting"]` tells you which weighting was used. Points with an empty or masked weight or error are left out.

### Leaving out an outlier

Mask the point. The value stays in the table and the graph marks it with a red cross, but fits and statistics leave it out.

| To do this | GUI | Python |
|---|---|---|
| Mask one point | right-click it, **Mask This Data Point**; or **Data → Data Masking → Mask Data Points (Click)** (`Ctrl+Shift+M`) | `t.mask_rows(2, "y")` (rows count from 0) |
| Mask an area | **Data → Data Masking → Mask Region (ROI)** | `g.mask_region(2.5, 3.5, 20, 40)` |
| Find outliers by a test and mask them | **Statistics → Descriptive Statistics → Outlier Test (Grubbs / ESD / Dixon)...** | `app.outlier(t, "y", mask_outliers=True)` |
| Remove the masks | **Data → Data Masking → Clear All Masks on Graph** | `g.clear_masks()`, `t.clear_masks()` |

A fit made from Python before the masking does not change. Run it again.

## 9. Launch options

Usage: `ToriGraph.exe [options] [file]`

| Option | Meaning | Example |
|---|---|---|
| `--lang=XX`, `-l=XX` | language (`ja` or `en`) | `ToriGraph.exe --lang=en` |
| `--ui-style <name>` | interface: `gui_1_0_0` (default) or `torigraph` (ribbon) | `--ui-style torigraph` |
| `--run-python <script> [args]` | run a Python script | `--headless --run-python plot.py D:\data\data.csv` |
| `--headless` | start without a window | see above |
| `--rpc-port <number>` | TCP port for automation (0 = automatic) | `--rpc-port 0` |
| `--rpc-port-file <path>` | write the address to a file | `--rpc-port-file ep.txt` |
| `--rpc-pipe <name>` | listen on a named pipe | `--rpc-pipe mytg` |
| `-m`, `--manual` | open the Quick Guide | |
| `-v`, `--version` / `-h`, `--help` | show the version / the usage | |

A script started with `--run-python` runs in its own folder, so give data files with their full paths. Exit codes and other details are in [CLI and automation](cli-and-automation.md).

## 10. Environment variables

| Variable | Meaning | Example |
|---|---|---|
| `TORIGRAPH_EXE` | the `ToriGraph.exe` that Python starts | `C:\Tools\ToriGraph\ToriGraph.exe` |
| `TORIGRAPH_UI_STYLE` | interface (your saved setting is not changed) | `torigraph` |
| `TORIGRAPH_PYTHON_EXECUTABLE` | the Python used from inside the app | `C:\Python313\python.exe` |
| `TORIGRAPH_RPC_ENDPOINT` | address for `tg.connect()` | `tcp://127.0.0.1:50000` |
| `TORIGRAPH_SETTINGS_INI` | keep the settings in this INI file | `D:\tg\settings.ini` |
| `TORIGRAPH_NO_OLE_REGISTER` | `1` leaves the PowerPoint registration alone (for development or trials) | `1` |
| `QT_OPENGL` | `software` draws 3D graphs in software (when the display is broken) | `software` |

## 11. Settings file and lab defaults

Your settings are stored in the Windows registry (`HKEY_CURRENT_USER\Software\ToriGraph\ToriGraph`). To move them to another PC, use **Preferences → Settings File → Export Settings...** and **Import Settings...**. The file also holds the style presets and frame presets you made.

To share settings within a lab, put a file named `torigraph-lab-defaults.ini` in the same folder as `ToriGraph.exe`.

```ini
[%General]
Language=ja
AutoSaveTime=10

[2DPlots]
ToriGraphStyleVersion=10
Curves\LineWidth=2
Curves\SymbolSize=7

[StylePresets]
NewGraphPreset=lab_slide_83mm

[ExportImage]
Resolution=600
```

- The order is: the user's own setting, then the lab file, then the built-in default. A setting that the user has changed is never overwritten.
- If a graph is open when you close ToriGraph, its look is remembered and counts as the user's own setting from then on.
- The `%` in `[%General]` is required. Without it the section is ignored.
- **If you write keys under `[2DPlots]`, add `ToriGraphStyleVersion=10` as well.** Without it, the `Curves\...` and `Ticks\...` values are replaced by the built-in ones for people who start ToriGraph for the first time.
- The safest way is to set up one PC as you like, export the settings, and keep only the lines you need.

| Key | Meaning | Built-in default |
|---|---|---|
| `[%General] Language` | language | `ja` on Japanese Windows |
| `[%General] UiStyle` | interface (`origin` = GUI 1.0.0, `torigraph` = ribbon) | `origin` |
| `[%General] UndoLimit` | number of undo steps | `50` |
| `[%General] AutoSave` / `AutoSaveTime` | keep a recovery copy / interval in minutes | `true` / `15` |
| `[StylePresets] NewGraphPreset` | preset for new graphs (`none` for no preset) | `isij_85mm` |
| `[StylePresets] SharedFolder` | folder with shared presets (`.json`) | none |
| `[2DPlots] Curves\LineWidth` / `Curves\SymbolSize` | line width / symbol size before a preset | `2` / `9` |
| `[2DPlots] Ticks\MajTicksLength` / `Ticks\MinTicksLength` | length of major / minor ticks (px) | `4` / `2` |
| `[ExportImage] Resolution` | export resolution in the GUI | `600` |
| `[ExportImage] ExportTransparency` | transparent background | `false` |
| `[Fitting] OutputPrecision` | digits in the results | `4` |
| `[Fitting] PasteResultsToPlot` | paste fit results onto the graph | `true` |
| `[ImportASCII] IgnoreLines` | lines to skip at the top of a file | `0` |

## 12. Shortcuts

**Preferences → Keyboard Shortcuts...** lists all of them, lets you search, and lets you change them. The tables show the defaults.

### Files and editing

| Action | GUI 1.0.0 | Ribbon |
|---|---|---|
| Help | `F1` | `F1` |
| Open / Save / Save as | `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` | same |
| Undo / Redo | `Ctrl+Z` / `Ctrl+Shift+Z` | same (`Ctrl+Y` also redoes) |
| Import CSV or text | `Ctrl+K` | `Ctrl+Alt+I` |
| Re-import the source file | `Ctrl+4` | — |
| Find and replace | `Ctrl+F` | — |
| Options | `Ctrl+U` | — |
| Find a command by name | `Ctrl+Alt+K` | `Ctrl+K` |
| Python console | `Ctrl+Alt+Y` | `F9` |

### Graphs

| Action | GUI 1.0.0 | Ribbon |
|---|---|---|
| Copy for PowerPoint | `Ctrl+J` | `Ctrl+Shift+O` |
| Copy as an image | `Ctrl+Alt+O` | `Ctrl+Alt+C` |
| Export the graph | `Ctrl+G` | `Ctrl+Shift+E` |
| Copy / paste format | `Ctrl+Alt+C` / `Ctrl+Alt+V` | `Ctrl+Shift+C` / `Ctrl+Shift+V` |
| Rescale to show all data | `Ctrl+R` | `Ctrl+R` |
| Rebuild the legend | `Ctrl+L` | `Ctrl+L` |
| Add error bars | `Ctrl+B` | `Ctrl+B` |
| Nonlinear fit | `Ctrl+Y` | `Ctrl+Shift+Y` |
| Layer contents | `F12` | `Ctrl+Shift+D` |
| Object Manager | `Alt+8` | `Ctrl+Shift+I` |
| Page zoom in / out / whole page | `Ctrl+I` / `Ctrl+M` / `Ctrl+W` | — |
| Screen reader / data reader / select range | `2` / `3` / `4` | — / `Ctrl+D` / `Ctrl+Alt+S` |

In the ribbon interface `Ctrl+W` closes the window and `Ctrl+Q` quits.

### Mouse and keys on a graph

| Do this | Result |
|---|---|
| Double-click an axis title, legend or text | edit it in place |
| Right-click a curve | change colour, line width, line style, symbol |
| `[` / `]` | select the previous / next curve |
| Arrow keys | move the selection (`Shift`: 10 px, `Ctrl`: 1 px) |
| Wheel | scroll the page (`Shift`: sideways) |
| `Ctrl`+wheel inside the frame | zoom the X and Y axes around the pointer |
| `Alt` (or `Shift`)+wheel over an axis | zoom that axis only |
| `Ctrl`+wheel outside the frame | zoom the page |
| `Esc` | leave the current tool or edit |

In the ribbon interface the wheel alone zooms the axes inside the frame.

## 13. Recipes

Run "Setup" once, then paste the recipe you need.

```python
# Setup
import torigraph as tg

app = tg.launch()
t = app.create_table({
    "Strain": [0, 1, 2, 3, 4],
    "Stress": [0, 210, 405, 480, 500],
    "SD":     [5, 8, 10, 12, 12],
    "Rate":   [1, 2, 4, 8, 16],
}, name="Data")
g = app.plot_xy(t, "Strain", ["Stress"], y_err_cols=["SD"],
                xlabel="Strain, ε (%)", ylabel="Stress, σ (MPa)")
```

When you are done, `app.close()` closes ToriGraph.

### Save a one-column ISIJ figure at 600 dpi

```python
g.apply_style_preset("isij_85mm")
g.set_axis("x", lim=(0, 5), step=1)
g.set_axis("y", lim=(0, 600), step=100)
g.auto_layout()
g.export("fig1.tif", dpi=600)
g.export("fig1.pdf")
```

### Put two graphs side by side as (a), (b) at two-column width

```python
g2 = app.plot_xy(t, "Strain", ["Rate"], xlabel="Strain, ε (%)", ylabel="Rate (1/s)")
m = app.merge_graphs([g, g2], cols=2)
m.apply_style_preset("journal_2col_175mm")
m.set_panel_labels()
m.export("fig2.png", dpi=600)
```

### Put two graphs on one slide (18 pt text)

```python
g2 = app.plot_xy(t, "Strain", ["Rate"], xlabel="Strain, ε (%)", ylabel="Rate (1/s)")
app.to_pptx("weekly.pptx", [g, g2], per_slide=2,
            preset="lab_slide_83mm", overwrite=True)
```

### Update the same slide after changing the graph

```python
app.to_pptx("weekly.pptx", [g], preset="lab_slide_83mm", overwrite=True)
g.set_curve_style(0, color="#D55E00")
app.to_pptx("weekly.pptx", [g], deck="weekly.pptx", replace=True, overwrite=True)
```

### Fit a line using the error bars as weights

```python
r = app.fit_linear(graph=g, x_max=2, weighting="instrumental")
print(f"slope {r['slope']:.1f} ± {r['slope_se']:.1f} MPa/%, R² = {r['r2']:.4f}")
```

### Logarithmic Y axis with 10ⁿ labels

```python
h = app.plot_xy(t, "Strain", ["Rate"], style="scatter", marker="o")
h.set_axis("y", scale="log10", lim=(1, 100), tick_format="superscript",
           title="Strain rate (1/s)")
h.export("log.png", dpi=300)
```

### Add other data on the right Y axis

```python
g.add_curve(t, "Rate", right_axis=True, color="#D55E00", marker="^")
g.set_axis("right", title="Rate (1/s)")
g.set_legend(position="top_left")
g.export("double_y.png", dpi=300)
```

### Plot every CSV file in a folder

```python
from pathlib import Path

for csv in Path(".").glob("*.csv"):
    d = app.import_csv(csv)
    k = app.plot_xy(d, 0, [1])
    k.apply_style_preset("isij_85mm")
    k.export(csv.with_suffix(".png"), dpi=600)
```

For an argument that is not listed here, ask the app: `app.describe_api("graph.set_axis")`. All methods are listed in the [Python API reference](../python/API.md).

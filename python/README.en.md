# ToriGraph Python Automation SDK (`torigraph 1.0.0`)

**English** | [日本語](README.md)

Related documentation: [ToriGraph Main README (English)](../README.md) · [CLI & Automation Reference](../docs/cli-and-automation.md) · [PowerPoint OLE & `.pptx` Guide](../docs/powerpoint-ole.md)

`torigraph` (v1.0.0) is the official client SDK for automating **every operation** in **ToriGraph 1.0.0** deterministically, headlessly, and non-interactively from Python scripts and AI agents (`248` cataloged JSON-RPC 2.0 methods across `13` domains).

- **Zero Core Dependencies (except `to_pptx`)**: `import torigraph as tg` and all plotting/analysis RPCs load immediately using only the Python 3.8+ standard library (`python-pptx` is only required when calling the PowerPoint `.pptx` generator `to_pptx()`).
- **Zero-Friction NumPy / Pandas / Polars / `pathlib.Path` Support**: Duck-typed support for `np.ndarray`, `pd.DataFrame` (automatic preservation and round-tripping of `df.attrs["units"]` / `"long_names"`), and `pl.DataFrame`.
- **Zero-COM Native PowerPoint OLE Deck Generation (`to_pptx`)**: Generates and incrementally updates `.pptx` slides containing editable `ToriGraph.Graph.1` vector OLE objects (re-editable on double-click in PowerPoint) without ever touching `POWERPNT.EXE` or the OS clipboard (requires `python-pptx`).
- **AI-Agent Autonomy**: Includes single-round-trip atomic rollback execution (`with app.batch():`), self-healing layout (`g.auto_layout()`), reproducible Python script export from existing graphs (`g.to_python_script()`), and a full self-discovery RPC catalog (`app.describe_api()`).

---

## 1. Setup / Installation

Install the bundled `python/` directory in editable mode (or add it to `PYTHONPATH`):

```bash
pip install -e ./python
# Optional, required only for PowerPoint native OLE deck export (to_pptx):
pip install python-pptx
```

When running from ToriGraph's built-in **Python Automation Console** or via the CLI `--run-python script.py` flag, `PYTHONPATH` and `TORIGRAPH_RPC_ENDPOINT` are configured automatically, so `import torigraph as tg` works immediately without installation.

---

## 2. Connecting & Launching

```python
import torigraph as tg

# A. Launch a fresh headless child process (auto-cleaned up on exiting the with block)
with tg.launch(headless=True, language="en") as app:
    print(app.info())

# B. Connect to an existing session if endpoint (argument or TORIGRAPH_RPC_ENDPOINT) is set,
#    otherwise launch headless (ideal for standalone reproducible scripts)
with tg.connect_or_launch() as app:
    print(app.supported_methods()[:5])

# C. Connect to a running ToriGraph instance (from in-app console or --rpc-port)
#    (If endpoint is omitted, an error guides you to pass pipe://... or use connect_or_launch())
# app = tg.connect("tcp://127.0.0.1:18900")
```

### Authentication (Token Resolution Order)

Loopback TCP connections authenticate via `rpc.auth`. Tokens are resolved in the following precedence order (highest first):

1. Explicit `tg.connect(..., token="...")` argument (or `?token=...` query parameter in the endpoint URL)
2. `TORIGRAPH_RPC_TOKEN` environment variable
3. Local token file `tcp_<port>.token` (Windows: `%LOCALAPPDATA%\ToriGraph\rpc\`, Linux/macOS: `$XDG_DATA_HOME/ToriGraph/rpc/`, etc.; loopback hosts only)

Even if a stale `tcp_<port>.token` file remains from a previous session, the explicit argument and `TORIGRAPH_RPC_TOKEN` take precedence.

### Timeouts, Reconnection, and Version Checks

- The `timeout` parameter in `launch(timeout=30)` bounds process start-up and initial connection. The per-RPC response wait is separate and defaults to `tg.DEFAULT_RPC_TIMEOUT` (120 seconds).
- To extend the wait for a single heavy operation, pass `app.call("analysis.xxx", ..., rpc_timeout=600)`; to change it for the whole session, use `tg.launch(rpc_timeout=600)` or assign `app.rpc_timeout = 600`.
- Responses are matched by JSON-RPC `id`. When a timeout expires (`ToriGraphTimeoutError`, a subclass of `TransportError`) or the peer disconnects (`ToriGraphDisconnectedError`, also a `TransportError`), the connection is invalidated so late responses are never mistaken for subsequent calls.
- Sessions opened with `connect`, `connect_or_launch`, or `launch` can be reattached to the same endpoint with `app.reconnect()`, preserving all windows, tables, and graphs inside ToriGraph.
- On connect, the SDK compares the ToriGraph application version against the SDK version and emits `tg.ToriGraphVersionWarning` on mismatch (skip with `check_version=False`). Reinstalling the SDK bundled with the application (`scripts/install-python-sdk.ps1`) aligns the versions.

### Running Tests

```bash
pip install -e "./python[test]"
pytest python/tests -m "not app"      # SDK-only tests (no ToriGraph executable required)
pytest python/tests -m "not slow"     # Includes live app tests (set TORIGRAPH_EXE)
pytest python/tests                   # Full suite including slow end-to-end tests
```

One-shot headless script execution from the command line:

```bash
ToriGraph.exe --headless --run-python batch_analysis.py
```

---

## 3. Practical Examples

### Example 1: Direct Pandas / NumPy Plotting + Tensile 0.2% Offset Yield & Kocks–Mecking Work-Hardening

```python
import numpy as np
import pandas as pd
import torigraph as tg

with tg.launch(headless=True) as app:
    strain = np.linspace(0.0, 0.16, 161)
    stress = np.where(
        strain <= 0.004,
        71000.0 * strain,
        284.0 + 310.0 * (1.0 - np.exp(-18.0 * (strain - 0.004))),
    )

    df = pd.DataFrame({"Strain": strain * 100.0, "Stress": stress})
    df.attrs["units"] = {"Strain": "%", "Stress": "MPa"}
    df.attrs["long_names"] = {"Strain": "Nominal strain, e", "Stress": "Nominal stress, σ"}

    # Plot directly from a DataFrame (units and long names are applied automatically)
    g = app.plot_xy(df, "Strain", "Stress", style="line", lw=1.8, color="#0072B2")
    g.isij_style()  # Apply ISIJ 85 mm width, inward ticks, non-bold Arial in one call

    # Young's modulus E, 0.2% offset yield stress, UTS + Kocks–Mecking work-hardening analysis
    tensile = g.analyze_tensile(offset=0.002, plot_construction=True)
    km = g.analyze_work_hardening(smooth_window=11, create_plot=True, plot_mode="kocks_mecking")
    print(f"sigma_0.2 = {tensile['offset_yield_stress']:.1f} MPa, KM = {km}")

    # Round-trip worksheet back to a DataFrame with metadata intact
    tbl = app.table(g.info()["layers"][0]["curves"][0]["table"])
    df_roundtrip = tbl.to_dataframe()
    assert df_roundtrip.attrs["units"]["Stress"] == "MPa"
```

### Example 2: Zero-COM PowerPoint Native Editable OLE Deck Creation & Incremental Updates (`to_pptx`)

> **Required optional package**: `app.to_pptx()` / `g.to_pptx()` requires `pip install python-pptx` (not needed when importing `torigraph`; `python-pptx` is loaded lazily when `to_pptx()` is called).

Without ever touching `POWERPNT.EXE` or the OS clipboard, `to_pptx()` uses OpenXML + Win32 `StgCreateDocfile` (`ToriGraph.Graph.1`, CLSID `{8E6B9541-3C74-4D28-A915-7D84E5A12001}`) to embed vector EMF + OLE objects that open directly in ToriGraph for re-editing on double-click in PowerPoint. Strict OOXML templates are unsupported (re-save as standard `.pptx` first), and payloads exceeding the 128 MB single-stream or 256 MB CFB container guard fall back safely to per-graph scope or a static EMF image.

```python
from pathlib import Path
import torigraph as tg

with tg.launch(headless=True) as app:
    # Load built-in materials science sample datasets (tensile, hydrogen TDS, XRD, diffusion, CT strain, Weibull)
    s1 = app.load_sample_dataset("tensile_alznmg", auto_plot=True)
    s2 = app.load_sample_dataset("xrd_aged_alloy", auto_plot=True)
    g1, g2 = app.graph(s1["graph"]), app.graph(s2["graph"])

    # 1. Auto-grid placement onto new 16:9 slides (per_slide = 1 | 2 | 3 | 4 | 6)
    #    Recommended preset: "lab_slide_83mm" (83.3 mm / 12.9 pt, auto-placed at 140% = 18 pt)
    #    * Graphs styled earlier with lab_slide_83mm / g.lab_slide_style() also keep 140% auto-placement
    #    * 3D graphs (Graph3D) skip style preset application; 2D graph RPC errors propagate normally
    app.to_pptx(
        Path("weekly_report.pptx"),
        [g1, g2],
        per_slide=2,
        preset="lab_slide_83mm",
        titles=["Tensile Properties and XRD Profile of Aged Al-Zn-Mg Alloy"],
    )

    # 2. Idempotently update embedded OLE shapes (alt_text="torigraph:<graph_name>") in an existing deck
    #    Preserves manual position, size, and Z-order adjustments made in PowerPoint!
    #    * Overwriting an existing output path (whether deck == path or not) requires overwrite=True;
    #      otherwise FileExistsError (or ValueError for deck == path) is raised. Writes are atomic via os.replace.
    #    * If per-graph OLE export fails/is unsupported, default allow_whole_project=False raises ToriGraphError
    #      instead of silently embedding the entire project.
    app.to_pptx("weekly_report.pptx", [g1, g2], deck="weekly_report.pptx", replace=True, overwrite=True)

    # 3. Replace named placeholders on a template or place by explicit cm box coordinates
    # app.to_pptx("out.pptx", [g1], deck="template.pptx", replace=[(2, "Picture 3")])
    # g1.to_pptx("single_slide.pptx", box=(2.5, 3.0, 14.0))  # (left_cm, top_cm, width_cm)
```

### Example 3: Atomic Batching (`app.batch`), Self-Healing Layout (`auto_layout`), and Python Script Export

```python
import torigraph as tg

with tg.launch(headless=True) as app:
    # Combine all proxy operations inside the with block into a single JSON-RPC round-trip
    # with unified replot and undo; atomic=True rolls back the entire workspace on error.
    # * Synchronous reads inside the block (get_column / info / inspect / to_dataframe, etc.) raise BatchReadError.
    with app.batch(atomic=True, defer_replot=True) as b:
        t = app.create_table(rows=5, cols=2)
        t.set_data_dict({"Condition": ["As-Q", "120°C", "160°C", "RRA", "OA"], "HV": [95, 182, 168, 195, 152]})
        g = app.plot_bars(t, x_col="Condition", y_cols="HV")
        g.isij_style()
        g.add_reference_line(value=180.0, orientation="horizontal", label="Target HV")

    # Automatically resolve clipping, tick collisions, legend/callout overlaps, and panel mismatches in one call
    g.auto_layout(pad_fraction=0.05, allow_outside_legend=True)

    # Reverse-generate a standalone reproducible Python script from the current graph
    script_src = g.to_python_script("reproduce_hv.py", standalone=True, embed_data="inline")
```

### Example 4: Materials Science, Hydrogen TDS, XRD Williamson–Hall & VASP Electronic Structure Workbench

```python
with tg.launch(headless=True) as app:
    # 1. Categorical bar / 100% stacked bar / polar (texture & anisotropy) plots
    g_stk = app.plot_stacked_bars(tbl_phase, x_col="Temper", y_cols=["Alpha", "Eta"], percent_100=True)
    g_pol = app.plot_polar(tbl_tex, theta_col="Azimuth_deg", r_cols=["Intensity"], theta_in_radians=False)

    # 2. Kissinger TDS / DSC thermal desorption trap activation energy Ed [kJ/mol, eV]
    kis = app.analyze_kissinger(
        tbl_tds,
        rate_col="HeatingRate_K_min",
        temp_col="PeakTemp_C",
        rate_in_k_per_hour=False,
        temp_in_celsius=True,
        top_axis_in_celsius=True,
    )

    # 3. XRD top Bragg d-spacing axis, Scherrer crystallite size, and Williamson–Hall microstrain (fcc/bcc/sc/hcp)
    xrd = g_xrd.analyze_xrd(
        wavelength=1.540598,       # Cu Kα1 (or xray_energy_kev=12.4 for synchrotron)
        instr_fwhm=0.05,
        crystal_system="fcc",      # Automatic indexing for fcc / bcc / sc / hcp (e.g. c_over_a=1.587)
        add_top_d_axis=True,
        create_wh_plot=True,
    )

    # 4. VASP / DFT spin-polarized Density of States (DOS) & electronic band structure plots
    dos = app.plot_vasp_dos(
        tbl_dos, energy_col="Energy_eV", dos_cols=["Total_Up", "d_Up"],
        down_dos_cols=["Total_Down", "d_Down"], fermi_energy=5.42,
    )
    bands = app.plot_vasp_bands(
        tbl_bands, k_col="k_dist", band_cols=["B1", "B2", "B3", "B4"],
        k_ticks=[(0.0, "Γ"), (1.05, "X"), (1.79, "M"), (2.84, "Γ")],
        fermi_energy=5.42, e_min=-6.0, e_max=6.0,
    )
```

---

## 4. AI Agent Self-Discovery, Geometric Layout Diagnostics & Lab Data Import

### A. Self-Discovery API Catalog (`app.describe_api`)

Fetch parameter types, defaults, enum choices, Python SDK signatures, and call examples for all RPC methods as JSON. When an invalid column name or enum choice is passed, `tg.RpcError` (`-32602`) populates `err.available` with valid candidates (and includes the first 10 in `str(err)`).

```python
catalog = app.describe_api()                    # All domains and methods
matsci = app.describe_api(domain="curvemath")   # Filter to curvemath.* domain
spec = app.describe_api("graph.auto_layout")    # Detailed schema for a single method
```

### B. Single-Call Geometry & Visual Diagnostics (`g.inspect()` / `g.diagnose_layout()`)

`g.inspect()` returns page dimensions, grid geometry, layer pixel rects, major tick positions and labels, curve valid point counts and clipping fractions, and legend/callout bounding boxes, while flagging the following deterministic layout warnings (automatically repairable via `g.auto_layout()`):

- `EMPTY_CURVE` / `CURVE_CLIPPED_BY_AXIS` / `NONPOSITIVE_DATA_ON_LOG_AXIS`
- `LEGEND_OVERLAPS_DATA` / `CALLOUT_OVERLAPS_LEGEND` / `CALLOUT_OVERLAPS_DATA`
- `TICK_LABEL_COLLISION` / `DISABLED_AXIS_HAS_TITLE_OR_CURVE` / `PANEL_CANVAS_SIZE_MISMATCH`

### C. Lab CSV / TSV / `.xy` / Rigaku `.ras` / Origin `.opj` Import

- `app.import_csv(path)`: Auto-detects UTF-8 / UTF-16 / Shift-JIS (CP932), promotes 2-row instrument headers `[name, units]` (e.g., Instron, Shimadzu), splits `"Nominal stress (MPa)"` units, and reads headerless whitespace-delimited `.xy`/`.dat` XRD data as well as Rigaku SmartLab `.ras` files.
- `app.import_opj(path)`: Imports Origin `.opj` project worksheets, matrices, histograms, and graphs.

---

## 5. API Naming: RPC Names vs. SDK Names

Commands accepted by ToriGraph (RPCs) and methods on this Python SDK have distinct naming conventions:

- **RPC names** follow `domain.name` (for example, `table.set_column_data`). Every RPC can be invoked directly via `app.call("table.set_column_data", table="Data1", col="A", data=[...])` or `app.table.set_column_data(...)`. List all RPCs and parameters via `app.describe_api()`.
- **SDK names** are the Pythonic methods. On proxies (`TableProxy`, etc.) where the target object is already bound, redundant `get_`, `_data`, or `table` prefixes/suffixes are dropped (`tbl.set_column()`, `tbl.info()`), analyses are grouped under `analyze_*`, and plots under `plot_*`. Otherwise, `Session` methods match the RPC suffix (`app.fit_linear()` = `analysis.fit_linear`).
- When multiple duplicate names existed for the same operation, one canonical name was chosen and the older names remain as **deprecated aliases**. Existing scripts continue to work, emitting `DeprecationWarning` when called (shown on stderr when running a script directly). To audit scripts strictly, run `python -W error::DeprecationWarning script.py`.

Key mappings (see the collapsible tables below for the full list):

| RPC Name | SDK Name | Deprecated Alias(es) |
|---|---|---|
| `table.get_info` | `tbl.info()` | `get_info` |
| `table.set_column_data` | `tbl.set_column()` | `set_column_data`, `set_col` |
| `table.get_column_data` | `tbl.get_column()` (returns list of values) | `get_column_data`, `get_col` |
| `table.set_column_meta` / `table.get_column_meta` | `tbl.set_meta()` / `tbl.get_meta()` | `set_column_meta` / `get_column_meta` |
| `table.column_stats` | `tbl.stats()` | `column_stats` |
| (Handled in SDK) | `tbl.get_data_dict()` | `to_dict` |
| `graph.auto_layout` | `g.auto_layout()` | `fix_layout` |
| `graph.add_inset_layer` | `g.add_inset()` | `add_inset_layer` |
| `graph.to_python` | `g.to_python()` (`dict`) / `g.to_python_script()` (`str`) | `app.export_python_script` |
| `curvemath.offset_yield` | `analyze_tensile()` | `offset_yield` |
| `curvemath.kocks_mecking` | `analyze_work_hardening()` | `kocks_mecking` |
| `curvemath.kissinger` | `app.analyze_kissinger()` | `kissinger`, `kissinger_plot` |
| `curvemath.xrd_analyze` | `analyze_xrd()` | `xrd_analyze` |
| `curvemath.vasp_dos` / `vasp_bands` | `app.plot_vasp_dos()` / `app.plot_vasp_bands()` | `vasp_dos`, `plot_dos` / `vasp_bands`, `plot_bands` |
| `gadget.clear` | `app.clear_gadgets()` | `clear_gadget` |
| `digitizer.extract` | `app.digitize()` | `extract_digitizer`, `digitize_image` |
| `stats.weibull` / `stats.roc` | `app.weibull()` / `app.roc()` | `weibull_fit` / `roc_analysis`, `roc_curve` |

### Type Annotations (`py.typed`)

The package ships a `py.typed` marker (PEP 561), enabling type hints and docstrings in editors and `mypy`. High-frequency methods (`fit_linear`, `fit_nonlinear`, `smooth`, `fft`, `plot_xy`, `g.export`, `to_pptx`) expose explicit typed signatures and docstrings. Methods accepting `**kwargs` forward parameters directly to the underlying RPC (inspect schemas via `app.describe_api("signal.fft_filter")`).

### Passing Data to `plot_xy`

```python
g = app.plot_xy(tbl, "Strain", ["Stress"])            # Worksheet columns (DataFrame / dict also accepted)
g = app.plot_xy(x=strain, y=stress)                    # Direct arrays
g = app.plot_xy(x=t, y=[y1, y2], y_err=[e1, e2])       # Multiple curves and error bars on shared X
g = app.plot_xy(strain, stress)                        # Positional arrays (legacy-compatible)
```

The second positional argument normally specifies the X column name; only when both the first and second arguments are arrays are they interpreted as `(x, y)` values. Passing a third positional argument (`y_cols`) in array mode raises `TypeError` to prevent confusion with error bars (`y_err=`) or plot style (`style=`).

### UI Language & UI Style (`GUI 1.0.0`)

Both `tg.launch()` and `tg.connect_or_launch()` default to `language=None`, preserving the user's configured ToriGraph UI language (Japanese on a fresh install). Scripts that depend on localized labels in generated plots should pass `language="ja"` or `language="en"` explicitly. `tg.connect()` never changes the language of an existing session.

ToriGraph 1.0.0 starts in **`GUI 1.0.0`** (classic menus + 4-edge toolbars) by default. You can inspect or switch the live interface style between `GUI 1.0.0` (`"gui_1_0_0"` / `"origin"`) and the optional **ToriGraph Ribbon UI** (`"torigraph"`) with `app.get_ui_style()` / `app.set_ui_style("gui_1_0_0", persist=False)`, or pass `extra_args=["--ui-style=gui_1_0_0"]` / `["--ui-style=torigraph"]` to `tg.launch()`. Non-persisting switches (`persist=False`) leave the user's saved `UiStyle` setting untouched.

### Style Presets (`isij_style` / `lab_slide_style` / `slide_style`)

- `g.isij_style()` (`isij_85mm`): Single-column ISIJ journal style (85 mm width, inward ticks).
- `g.lab_slide_style()` (`lab_slide_83mm`, **recommended for slides**): Lab slide style (83.3 mm width, 12.9 pt text). When `scale=` or a width-bearing `box=` is omitted in `to_pptx()`, graphs are automatically placed at 140% (18 pt on the slide)—including graphs styled beforehand via `g.lab_slide_style()` or `g.apply_style_preset("lab_slide_83mm")`.
- `g.slide_style()` (`slide_28pt`): Legacy large-format slide preset (185 mm width, 28 pt text). Use only when full-size 28 pt figures are explicitly needed.

### Return Values & Table Creation Notes

- `app.plot_histogram_cumulative()`, `app.plot_density2d(plot=True)`, and `app.plot_pole_figure(plot=True)` return a `GraphProxy` just like other `plot_*` methods (detailed results are available on `g.result`; passing `plot=False` returns the analysis `dict`). Combined analysis-and-plot methods `app.plot_vasp_dos()`, `app.plot_vasp_bands()`, and `app.plot_vasp_band_dos()` return a `dict` containing metadata.
- Passing `designations` as a positional list—e.g. `app.create_table(df, designations=["X", "Y", "yErr"])`—maps roles by column order into `{col_name: role}` so error-bar or Z columns are not overwritten as X/Y.
- `app.workbook("Book1")` returns a `WorkbookProxy`; dotted calls like `app.workbook.create(...)` as well as `app.new_workbook()` / `app.list_workbooks()` are also supported.

### Complete Method Reference

In addition to the 157 methods below, `Session` exposes 3 read-only properties (`app.endpoint`, `app.process`, `app.usable`).

<details><summary>`Session` (`app`): 157 methods</summary>

| RPC Name | SDK Name | Deprecated Alias(es) |
|---|---|---|
| `analysis.analyze_peaks` | `app.analyze_peaks()` |  |
| `analysis.batch_peaks` | `app.batch_peaks()` |  |
| `analysis.compare_datasets` | `app.compare_datasets()` |  |
| `analysis.compare_models` | `app.compare_models()` |  |
| `analysis.fit_global` | `app.fit_global()` |  |
| `analysis.fit_implicit_odr` | `app.fit_implicit_odr()` |  |
| `analysis.fit_linear` | `app.fit_linear()` |  |
| `analysis.fit_logistic` | `app.fit_logistic()` |  |
| `analysis.fit_mlr` | `app.fit_mlr()` |  |
| `analysis.fit_nonlinear` | `app.fit_nonlinear()` |  |
| `analysis.fit_piecewise` | `app.fit_piecewise()` |  |
| `analysis.fit_polynomial` | `app.fit_polynomial()` |  |
| `analysis.fit_quantile` | `app.fit_quantile()` |  |
| `analysis.fit_robust` | `app.fit_robust()` |  |
| `analysis.fit_surface_3d` | `app.fit_surface_3d()` |  |
| `analysis.fit_york` | `app.fit_york()` |  |
| `analysis.list_fit_models` | `app.list_fit_models()` |  |
| `app.activate_window` | `app.activate_window()` |  |
| `app.batch` | `app.batch()` |  |
| `app.check_updates` | `app.check_updates()` |  |
| `app.clone_window` | `app.clone_window()` |  |
| `app.close_window` | `app.close_window()` |  |
| `app.describe_api` | `app.describe_api()` |  |
| `app.get_focus_hud` | `app.get_focus_hud()` |  |
| `app.get_language` | `app.get_language()` |  |
| `app.get_ui_style` | `app.get_ui_style()` |  |
| `app.grab_gui_diagnostic` | `app.grab_gui_diagnostic()` |  |
| `app.import_csv` | `app.import_csv()` |  |
| `app.import_opj` | `app.import_opj()` |  |
| `app.import_xlsx` | `app.import_xlsx()` |  |
| `app.info` | `app.info()` |  |
| `app.list_actions` | `app.list_actions()` |  |
| `app.list_sample_datasets` | `app.list_sample_datasets()` |  |
| `app.list_windows` | `app.list_windows()` |  |
| `app.load_sample_dataset` | `app.load_sample_dataset()` |  |
| `app.new_project` | `app.new_project()` |  |
| `app.open_project` | `app.open_project()` |  |
| `app.recalculate` | `app.recalculate()` |  |
| `app.redo` | `app.redo()` |  |
| `app.rename_window` | `app.rename_window()` |  |
| `app.save_project` | `app.save_project()` |  |
| `app.set_focus_hud` | `app.set_focus_hud()` |  |
| `app.set_language` | `app.set_language()` |  |
| `app.set_recalc_mode` | `app.set_recalc_mode()` |  |
| `app.set_ui_style` | `app.set_ui_style()` |  |
| `app.set_workspace_mode` | `app.set_workspace_mode()` |  |
| `app.supported_methods` | `app.supported_methods()` |  |
| `app.trigger_action` | `app.trigger_action()` |  |
| `app.undo` | `app.undo()` |  |
| `app.window_info` | `app.window_info()` |  |
| `curvemath.arrhenius` | `app.arrhenius()` | `arrhenius_plot` |
| `curvemath.average_curves` | `app.average_curves()` |  |
| `curvemath.bragg_convert` | `app.bragg_convert()` |  |
| `curvemath.differentiate` | `app.differentiate_curve()` |  |
| `curvemath.eis_fit` | `app.eis_fit()` |  |
| `curvemath.eval` | `app.curve_eval()` | `curve_math`, `eval_curves` |
| `curvemath.fill_between` | `app.fill_between()` |  |
| `curvemath.integrate` | `app.integrate_curve()` |  |
| `curvemath.interpolate` | `app.interpolate_curve()` |  |
| `curvemath.intersections` | `app.intersections()` | `curve_intersections`, `find_intersections` |
| `curvemath.kissinger` | `app.analyze_kissinger()` | `kissinger`, `kissinger_plot` |
| `curvemath.kocks_mecking` | `app.analyze_work_hardening()` | `kocks_mecking` |
| `curvemath.lookup_xy` | `app.lookup_xy()` |  |
| `curvemath.normalize` | `app.normalize_curve()` |  |
| `curvemath.offset_yield` | `app.analyze_tensile()` | `offset_yield` |
| `curvemath.polygon_area` | `app.polygon_area()` |  |
| `curvemath.subtract_line` | `app.subtract_line()` | `subtract_straight_line` |
| `curvemath.tauc` | `app.tauc()` | `tauc_bandgap` |
| `curvemath.vasp_band_dos` | `app.plot_vasp_band_dos()` | `plot_band_dos`, `vasp_band_dos` |
| `curvemath.vasp_bands` | `app.plot_vasp_bands()` | `plot_bands`, `vasp_bands` |
| `curvemath.vasp_dos` | `app.plot_vasp_dos()` | `plot_dos`, `vasp_dos` |
| `curvemath.xrd_analyze` | `app.analyze_xrd()` | `xrd_analyze` |
| `digitizer.extract` | `app.digitize()` | `digitize_image`, `extract_digitizer` |
| `gadget.attach` | `app.attach_gadget()` |  |
| `gadget.clear` | `app.clear_gadgets()` | `clear_gadget` |
| `gadget.query` | `app.query_gadget()` |  |
| `gadget.set_roi` | `app.set_gadget_roi()` |  |
| `graph.auto_layout` | `app.auto_layout()` | `fix_layout` |
| `graph.drop_columns` | `app.drop_columns()` |  |
| `graph.export_ole` | `app.export_ole()` |  |
| `graph.merge_graphs` | `app.merge_graphs()` |  |
| `graph.to_python` | `app.to_python()` |  |
| `gui.click` | `app.gui_click()` |  |
| `gui.key` | `app.gui_key()` |  |
| `gui.layout_lint` | `app.gui_layout_lint()` |  |
| `gui.record_start` | `app.gui_record_start()` |  |
| `gui.record_status` | `app.gui_record_status()` |  |
| `gui.record_stop` | `app.gui_record_stop()` |  |
| `gui.replay` | `app.gui_replay()` |  |
| `gui.screenshot` | `app.gui_screenshot()` |  |
| `gui.tree` | `app.gui_tree()` |  |
| `gui.ui_lint` | `app.gui_ui_lint()` |  |
| `matrix.create`<br>`matrix.set_data` | `app.create_matrix()` |  |
| `ping` | `app.ping()` |  |
| `plot.3d_function` | `app.plot_3d_function()` |  |
| `plot.3d_matrix` | `app.plot_3d_matrix()` |  |
| `plot.3d_xyz` | `app.plot_3d_xyz()` |  |
| `plot.box` | `app.plot_box()` |  |
| `plot.color_scatter` | `app.plot_color_scatter()` |  |
| `plot.density2d` | `app.plot_density2d()` |  |
| `plot.double_y` | `app.plot_double_y()` |  |
| `plot.function` | `app.plot_function()` |  |
| `plot.histogram` | `app.plot_histogram()` |  |
| `plot.histogram_cumulative` | `app.plot_histogram_cumulative()` |  |
| `plot.matrix` | `app.plot_matrix()` |  |
| `plot.pareto` | `app.plot_pareto()` |  |
| `plot.pie` | `app.plot_pie()` |  |
| `plot.polar` | `app.plot_polar()` |  |
| `plot.pole_figure` | `app.plot_pole_figure()` |  |
| `plot.qq` | `app.plot_qq()` |  |
| `plot.stacked_bars` | `app.plot_stacked_bars()` |  |
| `plot.ternary` | `app.plot_ternary()` |  |
| `plot.vectors` | `app.plot_vectors()` |  |
| `plot.violin` | `app.plot_violin()` |  |
| `plot.waterfall` | `app.plot_waterfall()` |  |
| `plot.xy` | `app.plot_xy()` |  |
| `signal.coherence` | `app.coherence()` |  |
| `signal.decimate` | `app.decimate()` |  |
| `signal.envelope` | `app.envelope()` | `hilbert_envelope` |
| `signal.fft` | `app.fft()` |  |
| `signal.fft_filter` | `app.fft_filter()` |  |
| `signal.fsd` | `app.fsd()` | `fourier_self_deconvolution` |
| `signal.iir_filter` | `app.iir_filter()` |  |
| `signal.savgol_derivative` | `app.savgol_derivative()` |  |
| `signal.smooth` | `app.smooth()` |  |
| `signal.stft` | `app.stft()` |  |
| `signal.wavelet_cwt` | `app.wavelet_cwt()` |  |
| `signal.wavelet_denoise` | `app.wavelet_denoise()` |  |
| `signal.welch_psd` | `app.welch_psd()` |  |
| `stats.anova_oneway` | `app.anova_oneway()` | `anova_one_way` |
| `stats.anova_twoway` | `app.anova_twoway()` | `anova_two_way` |
| `stats.bland_altman` | `app.bland_altman()` |  |
| `stats.clustering` | `app.clustering()` |  |
| `stats.confidence_ellipse` | `app.confidence_ellipse()` | `add_confidence_ellipse` |
| `stats.correlation` | `app.correlation()` | `correlation_matrix` |
| `stats.kaplan_meier` | `app.kaplan_meier()` |  |
| `stats.nonparametric` | `app.nonparametric()` | `nonparametric_test` |
| `stats.normality` | `app.normality()` | `normality_test` |
| `stats.outlier` | `app.outlier()` | `outlier_test` |
| `stats.paired_plot` | `app.paired_plot()` | `paired_estimation_plot` |
| `stats.passing_bablok` | `app.passing_bablok()` |  |
| `stats.pca` | `app.pca()` |  |
| `stats.probability_plot` | `app.probability_plot()` |  |
| `stats.roc` | `app.roc()` | `roc_analysis`, `roc_curve` |
| `stats.weibull` | `app.weibull()` | `weibull_fit` |
| `table.create`<br>`table.set_data_dict` | `app.create_table()` |  |
| `table.paste_tsv` | `app.paste_tsv()` |  |
| `workbook.create` | `app.new_workbook()` |  |
| `workbook.list` | `app.list_workbooks()` |  |
| (Any RPC) | `app.call()` |  |
| (Handled in SDK) | `app.close()` |  |
| (Handled in SDK) | `app.plot_bars()` |  |
| (Handled in SDK) | `app.plot_heatmap()` |  |
| (Handled in SDK) | `app.reconnect()` |  |
| (Handled in SDK) | `app.set_category_labels()` |  |
| (Handled in SDK) | `app.to_pptx()` |  |
| (Handled in SDK) | `app.to_python_script()` | `export_python_script` |

</details>

<details><summary>`TableProxy` (`tbl = app.table("Name")`): 28 methods</summary>

| RPC Name | SDK Name | Deprecated Alias(es) |
|---|---|---|
| `app.redo` | `tbl.redo()` |  |
| `app.undo` | `tbl.undo()` |  |
| `table.add_column` | `tbl.add_column()` |  |
| `table.clear_masks` | `tbl.clear_masks()` |  |
| `table.column_stats` | `tbl.stats()` | `column_stats` |
| `table.export_csv` | `tbl.export_csv()` |  |
| `table.get_cell` | `tbl.get_cell()` |  |
| `table.get_column_data` | `tbl.get_column()` | `get_col`, `get_column_data` |
| `table.get_column_meta` | `tbl.get_meta()` | `get_column_meta` |
| `table.get_info` | `tbl.info()` | `get_info` |
| `table.get_masked_rows` | `tbl.get_masked_rows()` |  |
| `table.mask_rows` | `tbl.mask_rows()` |  |
| `table.paste_tsv` | `tbl.paste_tsv()` |  |
| `table.recalculate` | `tbl.recalculate()` |  |
| `table.remove_column` | `tbl.remove_column()` |  |
| `table.resize` | `tbl.resize()` |  |
| `table.row_stats` | `tbl.row_stats()` |  |
| `table.set_cell` | `tbl.set_cell()` |  |
| `table.set_column_data` | `tbl.set_column()` | `set_col`, `set_column_data` |
| `table.set_column_meta` | `tbl.set_meta()` | `set_column_meta` |
| `table.set_data_dict` | `tbl.set_data_dict()` |  |
| `table.set_formula` | `tbl.set_formula()` |  |
| `table.sort` | `tbl.sort()` |  |
| `table.to_matrix` | `tbl.to_matrix()` |  |
| `table.unmask_rows` | `tbl.unmask_rows()` |  |
| (Handled in SDK) | `tbl.get_data_dict()` | `to_dict` |
| (Handled in SDK) | `tbl.to_dataframe()` |  |
| (Handled in SDK) | `tbl.to_numpy()` |  |

</details>

<details><summary>`MatrixProxy` (`m = app.matrix("Name")`): 20 methods</summary>

| RPC Name | SDK Name | Deprecated Alias(es) |
|---|---|---|
| `app.redo` | `m.redo()` |  |
| `app.undo` | `m.undo()` |  |
| `matrix.analyze_2d_peaks` | `m.analyze_2d_peaks()` | `find_2d_peaks` |
| `matrix.determinant` | `m.determinant()` |  |
| `matrix.fft2d` | `m.fft2d()` |  |
| `matrix.filter2d` | `m.filter2d()` |  |
| `matrix.flip` | `m.flip()` |  |
| `matrix.get_data` | `m.get_data()` |  |
| `matrix.get_info` | `m.info()` | `get_info` |
| `matrix.invert` | `m.invert()` |  |
| `matrix.set_coordinates` | `m.set_coordinates()` |  |
| `matrix.set_data` | `m.set_data()` |  |
| `matrix.set_formula` | `m.set_formula()` |  |
| `matrix.to_table` | `m.to_table()` |  |
| `matrix.transpose` | `m.transpose()` |  |
| (Handled in SDK) | `m.plot_3d()` |  |
| (Handled in SDK) | `m.plot_contour()` |  |
| (Handled in SDK) | `m.plot_grayscale()` |  |
| (Handled in SDK) | `m.plot_heatmap()` |  |
| (Handled in SDK) | `m.to_numpy()` |  |

</details>

<details><summary>`GraphProxy` (`g = app.graph("Name")`): 74 methods</summary>

| RPC Name | SDK Name | Deprecated Alias(es) |
|---|---|---|
| `app.redo` | `g.redo()` |  |
| `app.undo` | `g.undo()` |  |
| `curvemath.offset_yield` | `g.analyze_tensile()` | `offset_yield` |
| `gadget.attach` | `g.attach_gadget()` |  |
| `gadget.clear` | `g.clear_gadgets()` | `clear_gadget` |
| `gadget.query` | `g.query_gadget()` |  |
| `gadget.set_roi` | `g.set_gadget_roi()` |  |
| `graph.add_arrow` | `g.add_arrow()` |  |
| `graph.add_error_band` | `g.add_error_band()` |  |
| `graph.add_inset_layer` | `g.add_inset()` | `add_inset_layer` |
| `graph.add_layer` | `g.add_layer()` |  |
| `graph.add_linked_layer` | `g.add_linked_layer()` |  |
| `graph.add_reference_line` | `g.add_reference_line()` |  |
| `graph.add_shaded_band` | `g.add_shaded_band()` |  |
| `graph.add_text` | `g.add_text()` |  |
| `graph.apply_frame_preset` | `g.apply_frame_preset()` |  |
| `graph.apply_palette` | `g.apply_palette()` |  |
| `graph.apply_series_scheme` | `g.apply_series_scheme()` |  |
| `graph.apply_square_frame` | `g.apply_square_frame()` |  |
| `graph.apply_style_preset` | `g.apply_style_preset()` |  |
| `graph.arrange_layers` | `g.arrange_layers()` |  |
| `graph.auto_layout` | `g.auto_layout()` | `fix_layout` |
| `graph.auto_place_legend` | `g.auto_place_legend()` |  |
| `graph.batch_clone` | `g.batch_clone()` |  |
| `graph.clear_masks` | `g.clear_masks()` |  |
| `graph.clear_reference_lines` | `g.clear_reference_lines()` |  |
| `graph.copy_format` | `g.copy_format()` |  |
| `graph.copy_image` | `g.copy_image()` |  |
| `graph.copy_ole` | `g.copy_ole()` |  |
| `graph.drop_columns` | `g.drop_columns()` |  |
| `graph.export` | `g.export()` |  |
| `graph.export_ole` | `g.export_ole()` |  |
| `graph.fit_layers_to_page` | `g.fit_layers_to_page()` |  |
| `graph.fit_page_to_layers` | `g.fit_page_to_layers()` |  |
| `graph.get_info` | `g.info()` | `get_info` |
| `graph.inspect` | `g.inspect()` |  |
| `graph.mask_region` | `g.mask_region()` |  |
| `graph.move_curve` | `g.move_curve()` |  |
| `graph.paste_format` | `g.paste_format()` |  |
| `graph.remove_layer` | `g.remove_layer()` |  |
| `graph.remove_marker` | `g.remove_marker()` |  |
| `graph.remove_reference_line` | `g.remove_reference_line()` |  |
| `graph.set_3d_options` | `g.set_3d_options()` | `set_options` |
| `graph.set_aspect_ratio` | `g.set_aspect_ratio()` |  |
| `graph.set_axis` | `g.set_axis()` |  |
| `graph.set_axis_break` | `g.set_axis_break()` |  |
| `graph.set_category_labels` | `g.set_category_labels()` |  |
| `graph.set_colorbar` | `g.set_colorbar()` |  |
| `graph.set_curve_style` | `g.set_curve_style()` |  |
| `graph.set_curve_visible` | `g.set_curve_visible()` |  |
| `graph.set_frame_linewidth` | `g.set_frame_linewidth()` |  |
| `graph.set_grid` | `g.set_grid()` |  |
| `graph.set_legend` | `g.set_legend()` |  |
| `graph.set_page_size` | `g.set_page_size()` |  |
| `graph.set_panel_labels` | `g.set_panel_labels()` |  |
| `graph.set_stack_offsets` | `g.set_stack_offsets()` |  |
| `graph.set_title` | `g.set_title()` |  |
| `graph.step_zoom_history` | `g.step_zoom_history()` |  |
| `graph.sync_axis_color` | `g.sync_axis_color()` |  |
| `graph.to_python` | `g.to_python()` |  |
| `plot.add_curve` | `g.add_curve()` |  |
| `plot.add_error_bars` | `g.add_error_bars()` |  |
| `plot.remove_curve` | `g.remove_curve()` |  |
| (Handled in SDK) | `g.analyze_work_hardening()` | `kocks_mecking` |
| (Handled in SDK) | `g.analyze_xrd()` | `xrd_analyze` |
| (Handled in SDK) | `g.bragg_convert()` |  |
| (Any RPC) | `g.call()` |  |
| (Handled in SDK) | `g.diagnose_layout()` |  |
| (Handled in SDK) | `g.isij_style()` |  |
| (Handled in SDK) | `g.lab_slide_style()` |  |
| (Handled in SDK) | `g.rebuild_density2d()` |  |
| (Handled in SDK) | `g.slide_style()` |  |
| (Handled in SDK) | `g.to_pptx()` |  |
| (Handled in SDK) | `g.to_python_script()` |  |

</details>

<details><summary>`WorkbookProxy` (`wb = app.workbook("Name")`): 9 methods</summary>

| RPC Name | SDK Name | Deprecated Alias(es) |
|---|---|---|
| `workbook.add_sheet` | `wb.add_sheet()` |  |
| `workbook.attach` | `wb.attach()` |  |
| `workbook.list` | `wb.info()` |  |
| `workbook.move_sheet` | `wb.move_sheet()` |  |
| `workbook.rename` | `wb.rename()` |  |
| `workbook.rename_sheet` | `wb.rename_sheet()` |  |
| `workbook.set_current` | `wb.set_current()` |  |
| `workbook.list` | `wb.sheets()` |  |
| `workbook.ungroup` | `wb.ungroup()` |  |

</details>

---

## 6. `to_python_script` Fidelity Matrix

`g.to_python_script()` (RPC `graph.to_python`) generates a Python script that recreates the graph. It reproduces the visual appearance (data, curves, axes, annotations), not the original fitting or analysis computations. If a graph contains elements that cannot be reproduced, the top of the generated script lists `# 未再現: ...` / un-reproduced comments—review them before running and adjust manually if needed.

| Element | Reproduced | Notes |
|---|---|---|
| Worksheet data, units, long names, column designations, formulas, masks | Yes | `embed_data="inline"` (default); `"csv"` exports and loads CSVs; `"reference"` references existing worksheets by name |
| Matrices (values, coordinate ranges, formulas) | Yes | |
| Line, scatter, line+symbol, spline, area, step, drop-line curves | Yes | Color, width, line style, symbol type/size, hollow symbols, skip/thinning, visibility |
| Function curves | Yes | |
| Error bars | Yes | Orientation (`x` / `y`) |
| Error bands | Yes | `g.add_error_band` (including asymmetric bands) |
| Dual-Y (right Y axis) | Yes | Second and subsequent curves attach to the right axis; if the first curve is on the right axis, flagged as un-reproduced |
| Bar charts (vertical / horizontal) | Partial | Plot type and category labels are reproduced; horizontal bar group offsets are flagged as un-reproduced |
| Stacked / 100% stacked bar charts | No | Bars are drawn overlapping (flagged as un-reproduced); rebuild with `app.plot_stacked_bars` |
| Histograms (including stacked panels), box, violin, pie, polar, ternary | Yes | |
| Multi-layer, linked layers, inset layers, panel labels | Yes | |
| Axes (range, log, inverted, ticks, title, font size, tick direction, label rotation), axis breaks, category labels, grids | Yes | |
| Reference lines, shaded bands, legends, text, arrows, page size | Yes | |
| Style presets | Yes | Re-applies the last preset used in the current session via `g.apply_style_preset`, then applies per-property overrides; preset history is not recorded across project reloads |
| Colormaps (contour / matrix plots) | Partial | Matrix, colorbar range, and level count |
| 3D graphs | Partial | Data, title, rotation, and orthogonal projection only; colors, axis ranges, etc. are flagged as un-reproduced |
| Waterfall / stack offsets | No | Curve offsets flagged as un-reproduced; reapply with `g.set_stack_offsets` |
| Vector plots | No | Rendered as connected lines instead of arrows (flagged as un-reproduced) |
| Color-mapped scatter, probability scales (log-normal / Gumbel / Weibull), custom tick labels | No | Flagged as un-reproduced |
| Curve fits | No | Fit curves are reproduced as numeric data; fit model/options and parameters are flagged as un-reproduced |
| Analysis outputs (0.2% offset yield, XRD, TDS numbers, etc.) | No | Drawn construction lines and annotations are recreated, but calculations are not re-run |

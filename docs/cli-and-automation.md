# ToriGraph CLI, JSON-RPC 2.0 & Python Automation Reference (v1.1.0)

**English** | [日本語](cli-and-automation.ja.md)

[Documentation Hub](README.md) · [Features & Analysis](features-and-analysis.md) · [Architecture](architecture.md) · [Python SDK (JA)](../python/README.md) · [Python SDK (EN)](../python/README.en.md)

This document covers the command-line interface (`scidavis/src/main.cpp`), environment variables, JSON-RPC 2.0 transport and authentication model (`libscidavis/src/PythonAutomationServer.cpp`), and the 13-domain Python SDK API catalog (`python/torigraph/client.py`) for **ToriGraph 1.1.0 (`GUI 1.0.0`)**.

---

## 1. Command-Line Interface (`ToriGraph.exe`)

```text
ToriGraph [options] [file_name]
```

### CLI Flags

| Flag | Arguments | Behavior |
| :--- | :--- | :--- |
| `-v`, `--version` | — | Print ToriGraph version (`ToriGraph 1.1.0`), release date (`2026-12-25`), and copyright to stdout and exit `0` (ignored after `--run-python`). |
| `-h`, `--help` | — | Show CLI usage options and exit `0`. Prints to stdout with `--headless` (or on Unix); shows a dialog on Windows GUI launches. |
| `-a`, `--about` | — | Show the About dialog and exit `0` (when passed as the sole argument without `--headless`). |
| `-l=XX`, `--lang=XX` | `XX` (`en`, `ja`, ...) | Start ToriGraph in the specified UI language (`en` or `ja`). |
| `--ui-style` | `gui_1_0_0` \| `torigraph` | Launch with **`GUI 1.0.0`** (default classic menu + 4-edge toolbar UI) or **ToriGraph Ribbon UI** (`torigraph`). Accepts `--ui-style <value>` or `--ui-style=<value>`. |
| `-m`, `--manual` | — | Open the ToriGraph quick guide (the page behind `F1`) in the default browser and exit `0` (when passed as the sole argument without `--headless`). |
| `-x`, `--execute` | `<script>` | Execute the script file given as the `[file_name]` argument. |
| `--headless` | — | Run without a visible GUI window for Python automation. Disables user settings persistence, disables crash-recovery prompts, initializes clipboard-only OLE on Windows, and starts a local JSON-RPC 2.0 server. |
| `--rpc-port` | `<port>` (`0–65535`) | Bind a loopback (`127.0.0.1`) JSON-RPC 2.0 TCP server to `<port>` (`0` = ephemeral OS-assigned port). Accepts `--rpc-port <port>` or `--rpc-port=<port>`. |
| `--rpc-port-file` | `<path>` | Atomically write the bound JSON-RPC endpoint URL (`pipe://...` or `tcp://127.0.0.1:...`) to `<path>` via `QSaveFile`. Accepts `--rpc-port-file <path>` or `--rpc-port-file=<path>`. |
| `--rpc-pipe` | `<name>` | Start a per-user local named pipe (`QLocalServer`) JSON-RPC 2.0 server with `<name>` (default when omitted in `--headless`: `torigraph_rpc_<PID>`). Accepts `--rpc-pipe <name>` or `--rpc-pipe=<name>`. |
| `--run-python` | `<script.py> [args...]` | Start an RPC server if not already active, inject `TORIGRAPH_RPC_ENDPOINT`, `TORIGRAPH_RPC_TOKEN` (if TCP), and `PYTHONPATH`, and run `<script.py>`. All arguments after `<script.py>` are forwarded to the Python script (except `--headless` / `--rpc-*` parsed by ToriGraph). |
| `-Embedding`, `/Embedding` | — | Windows COM/OLE Out-of-Process server mode (`ToriGraph.Graph.1`) launched by PowerPoint/Word for embedded object editing. |
| `--` | — | End ToriGraph option parsing; remaining arguments pass through as `[file_name]` or Python script arguments. |
| `[file_name]` | `<path>` | Optional file to open on startup: `.sciprj`, `.sciprj.gz`, `.qti`, `.qti.gz`, `.opj`, `.opju`, `.ogm`, `.ogw`, `.ogg`, `.org`, `.xlsx`, `.xlsm`, `.py`, or ASCII data file. |

### Exit Codes

| Code | Meaning |
| :--- | :--- |
| `0` | Normal exit (`--version`, `--help`, `--about`, `--manual`, normal GUI shutdown, or `--headless --run-python` script exiting `0`). |
| `2` | CLI validation or RPC startup error: invalid `--rpc-port` value (non-integer or outside `0–65535`), missing flag value (`--rpc-port`, `--rpc-port-file`, `--rpc-pipe`, `--run-python`, `--ui-style`), failure to bind the requested RPC pipe/TCP port, or failure to write `--rpc-port-file`. |
| `<script rc>` / `1` | Under `--headless --run-python`, ToriGraph exits with the Python child process's exit code (or `1` on abnormal termination or interpreter launch failure). |

---

## 2. Environment Variables

| Variable | Purpose |
| :--- | :--- |
| `TORIGRAPH_RPC_ENDPOINT` | Active RPC endpoint URI (`pipe://<name>` or `tcp://127.0.0.1:<port>`). Read by `torigraph.connect()` and automatically injected by `--run-python` and the in-app Python Automation Console. |
| `TORIGRAPH_RPC_TOKEN` | 256-bit hex bearer token for authenticating `rpc.auth` on loopback TCP endpoints. Automatically injected by `--run-python` when listening on TCP. |
| `TORIGRAPH_EXE` | Explicit path to `ToriGraph.exe` used by `torigraph.launch()` / `torigraph.connect()` when auto-spawning a headless ToriGraph process (set automatically by the Windows installer). |
| `TORIGRAPH_UI_STYLE` | Override initial UI style (`gui_1_0_0` for **`GUI 1.0.0`**, or `torigraph` for Ribbon UI) without altering saved user settings. |
| `TORIGRAPH_NO_OLE_REGISTER` | When set to a non-zero value, suppresses automatic startup HKCU COM/OLE registry writes (`SciDAVisOle::ensureRegistrationAtStartup()`). Always set by `scripts/dev.ps1` and test runners so dev builds do not overwrite an installed release. |
| `TORIGRAPH_NO_JA_UI_FONT` | When set, ToriGraph behaves as if BIZ UDPGothic were not installed (UI and graphs stay in Arial with the Windows substitute). For testing; see section 4 of [Troubleshooting](troubleshooting.md). |
| `QT_OPENGL` | Set to `software` in headless, RDP, or CI environments without hardware OpenGL drivers (falls back cleanly for `QwtPlot3D` and Qt widgets). |
| `QT_FONT_DPI` | Override Qt logical DPI (set to `96` in `scripts/dev.ps1` and visual regression tests for deterministic pixel metrics across displays). |
| `TORIGRAPH_NTFY_TOPIC` | Topic name used by `scripts/notify-phone.ps1` (`dev.ps1 ... -Notify`) to send push notifications on build/test completion. |
| `TORIGRAPH_PYTHON_EXECUTABLE` | Optional override for the Python interpreter path used by `--run-python` and the in-app Python Automation Console. |
| `TORIGRAPH_SETTINGS_INI` | Optional INI file path isolating `QSettings` from the user registry/profile (used during automated testing). |

---

## 3. JSON-RPC 2.0 Transport & Security Model

ToriGraph speaks **newline-delimited UTF-8 JSON-RPC 2.0** frames (enforcing a 64 MiB maximum frame limit).

### Why Interactive GUI Does Not Expose an Unsolicited RPC Listener
When ToriGraph is launched normally (`ToriGraph.exe` without `--headless`, `--rpc-port`, `--rpc-port-file`, `--rpc-pipe`, or `--run-python`), `main.cpp` explicitly keeps `PythonAutomationServer::stop()` active. No TCP socket or named pipe is opened unless the user intentionally runs an automation launch or opens the Python Automation Console.

### Local Named Pipe (`pipe://<name>`) — Preferred Default
- **Default in `--headless`, `--run-python`, and Python Automation Console**: ToriGraph tries `startLocalPipe()` first before falling back to loopback TCP (`127.0.0.1:0`).
- **OS-Level Access Control**: `QLocalServer` is configured with `QLocalServer::UserAccessOption`, restricting connections to the current logged-in OS user (`\\.\pipe\<name>` on Windows; `$TMPDIR/<name>` or `/tmp/<name>` Unix socket on Linux/macOS). Because OS ACLs enforce same-user isolation, pipe connections require no separate token handshake.

### Loopback TCP (`tcp://127.0.0.1:<port>`) & Token Authentication
- **Loopback Binding**: TCP listeners bind strictly to `127.0.0.1`.
- **Mandatory `rpc.auth` Handshake**: Every new TCP connection must send `{"jsonrpc":"2.0","id":0,"method":"rpc.auth","params":{"token":"..."}}` as its first request. Tokens are 256-bit random hex strings compared in constant time; unauthenticated calls return JSON-RPC error `-32001` (`Unauthorized: rpc.auth required`) and close the socket.
- **Per-User Token File**: When TCP starts, the token is written to `%LOCALAPPDATA%\ToriGraph\rpc\tcp_<port>.token` (on Windows, locked down to owner-only ACLs) and removed on server shutdown.
- **Client Token Resolution Priority** (`python/torigraph/client.py` `_resolve_tcp_auth_token`):
  1. Explicit `token=...` argument passed to `tg.connect(...)`
  2. Query parameter on the endpoint URI (`tcp://127.0.0.1:<port>?token=...`)
  3. `TORIGRAPH_RPC_TOKEN` environment variable
  4. Local `tcp_<port>.token` file (for loopback hosts only)
  *(This strict precedence ensures a stale `tcp_<port>.token` file from a prior crashed session never overrides an explicit token or `TORIGRAPH_RPC_TOKEN`.)*

### In-App Python Automation Console
Opening **Tools → Python Automation Console** (or `Ctrl+Alt+Y` in `GUI 1.0.0`) starts the local RPC server on demand and launches scripts with `TORIGRAPH_RPC_ENDPOINT`, `TORIGRAPH_RPC_TOKEN` (if TCP), `PYTHONUTF8=1`, and `PYTHONPATH` pointing to ToriGraph's bundled `python/` directory so `import torigraph as tg` works immediately without installing into site-packages.

---

## 4. API Map (13 Domains / 248 Cataloged Methods)

From `kApiCatalogSpecs[]` in `libscidavis/src/PythonAutomationServer.cpp` (`ping` + 247 dotted domain methods = **248 total methods**):

| Domain | Count | Scope & Representative Methods |
| :--- | :---: | :--- |
| `app` | 34 | `ping` + 33 `app.*` methods: lifecycle (`app.info`, `app.new_project`, `app.open_project`, `app.save_project`), self-discovery (`app.supported_methods`, `app.describe_api`), atomic pipelines (`app.batch`), importers (`app.import_csv`, `app.import_opj`, `app.import_xlsx`), curated datasets (`app.list_sample_datasets`, `app.load_sample_dataset`), MDI management (`app.list_windows`, `app.window_info`, `app.activate_window`, `app.rename_window`, `app.close_window`, `app.clone_window`), i18n (`app.set_language`, `app.get_language`), recalc (`app.set_recalc_mode`, `app.recalculate`), undo/redo (`app.undo`, `app.redo`), UI (`app.set_focus_hud`, `app.get_focus_hud`, `app.set_workspace_mode`, `app.get_ui_style`, `app.set_ui_style`, `app.check_updates`, `app.list_actions`, `app.trigger_action`, `app.grab_gui_diagnostic`). |
| `workbook` | 11 | Multi-sheet containers: `workbook.create`, `workbook.list`, `workbook.add_sheet`, `workbook.attach_sheet`, `workbook.detach_sheet`, `workbook.set_current`, `workbook.move_sheet`, `workbook.rename_sheet`, `workbook.rename`, `workbook.delete_sheet`, `workbook.ungroup`. |
| `table` | 25 | Worksheet CRUD & transforms: `table.create`, `table.get_info`, `table.resize`, `table.add_column`, `table.remove_column`, `table.set_column_data`, `table.get_column_data`, `table.set_data_dict`, `table.paste_tsv`, `table.set_cell`, `table.get_cell`, `table.set_column_meta`, `table.set_col_metadata`, `table.get_column_meta`, `table.set_formula`, `table.recalculate`, `table.mask_rows`, `table.unmask_rows`, `table.clear_masks`, `table.get_masked_rows`, `table.sort`, `table.column_stats`, `table.row_stats`, `table.export_csv`, `table.to_matrix`. |
| `matrix` | 14 | 2D numeric grids: `matrix.create`, `matrix.get_info`, `matrix.set_coordinates`, `matrix.set_data`, `matrix.get_data`, `matrix.set_formula`, `matrix.transpose`, `matrix.invert`, `matrix.determinant`, `matrix.flip`, `matrix.fft2d`, `matrix.filter2d`, `matrix.analyze_2d_peaks`, `matrix.to_table`. |
| `plot` | 25 | Plot creation & curve wiring: `plot.xy`, `plot.stacked_bars`, `plot.add_curve`, `plot.remove_curve`, `plot.add_error_bars`, `plot.double_y`, `plot.waterfall`, `plot.histogram`, `plot.histogram_cumulative`, `plot.box`, `plot.violin`, `plot.pareto`, `plot.qq`, `plot.pie`, `plot.vectors`, `plot.ternary`, `plot.polar`, `plot.color_scatter`, `plot.density2d`, `plot.pole_figure`, `plot.function`, `plot.matrix`, `plot.3d_matrix`, `plot.3d_xyz`, `plot.3d_function`. |
| `graph` | 56 | Page/layer/axis/style/inspection/export: `graph.get_info`, `graph.inspect`, `graph.auto_layout`, `graph.fix_layout`, `graph.to_python`, `graph.add_layer`, `graph.remove_layer`, `graph.add_linked_layer`, `graph.add_inset_layer`, `graph.add_inset`, `graph.arrange_layers`, `graph.merge_graphs`, `graph.set_page_size`, `graph.fit_page_to_layers`, `graph.fit_layers_to_page`, `graph.apply_style_preset`, `graph.apply_frame_preset`, `graph.set_aspect_ratio`, `graph.copy_format`, `graph.paste_format`, `graph.batch_clone`, `graph.set_title`, `graph.set_axis`, `graph.set_category_labels`, `graph.sync_axis_color`, `graph.set_axis_break`, `graph.step_zoom_history`, `graph.add_reference_line`, `graph.remove_reference_line`, `graph.clear_reference_lines`, `graph.add_shaded_band`, `graph.add_error_band`, `graph.rebuild_density2d`, `graph.set_grid`, `graph.set_curve_style`, `graph.set_curve_visible`, `graph.move_curve`, `graph.set_stack_offsets`, `graph.apply_series_scheme`, `graph.apply_palette`, `graph.set_colorbar`, `graph.set_legend`, `graph.auto_place_legend`, `graph.set_panel_labels`, `graph.apply_square_frame`, `graph.drop_columns`, `graph.add_text`, `graph.add_arrow`, `graph.remove_marker`, `graph.mask_region`, `graph.clear_masks`, `graph.export`, `graph.copy_image`, `graph.copy_ole`, `graph.export_ole`, `graph.set_3d_options`. |
| `gui` | 10 | Live GUI inspection, recording, replay & lint: `gui.record_start`, `gui.record_stop`, `gui.record_status`, `gui.replay`, `gui.tree`, `gui.click`, `gui.key`, `gui.screenshot`, `gui.layout_lint`, `gui.ui_lint`. |
| `analysis` | 17 | Fitting & peak deconvolution: `analysis.list_fit_models`, `analysis.fit_linear`, `analysis.fit_york`, `analysis.fit_polynomial`, `analysis.fit_nonlinear`, `analysis.fit_global`, `analysis.fit_piecewise`, `analysis.fit_robust`, `analysis.fit_quantile`, `analysis.fit_logistic`, `analysis.fit_mlr`, `analysis.fit_implicit_odr`, `analysis.fit_surface_3d`, `analysis.compare_models`, `analysis.compare_datasets`, `analysis.analyze_peaks`, `analysis.batch_peaks`. |
| `gadget` | 4 | ROI & cursor gadgets: `gadget.attach`, `gadget.set_roi`, `gadget.query`, `gadget.clear`. |
| `signal` | 13 | Filtering & transforms: `signal.smooth`, `signal.savgol_derivative`, `signal.fft`, `signal.fft_filter`, `signal.iir_filter`, `signal.stft`, `signal.envelope`, `signal.wavelet_cwt`, `signal.wavelet_denoise`, `signal.welch_psd`, `signal.coherence`, `signal.decimate`, `signal.fsd`. |
| `curvemath` | 22 | Math & Materials Science Workbench: `curvemath.eval`, `curvemath.average_curves`, `curvemath.normalize`, `curvemath.integrate`, `curvemath.differentiate`, `curvemath.interpolate`, `curvemath.subtract_line`, `curvemath.intersections`, `curvemath.lookup_xy`, `curvemath.polygon_area`, `curvemath.fill_between`, `curvemath.offset_yield`, `curvemath.arrhenius`, `curvemath.tauc`, `curvemath.eis_fit`, `curvemath.kissinger`, `curvemath.kocks_mecking`, `curvemath.xrd_analyze`, `curvemath.bragg_convert`, `curvemath.vasp_dos`, `curvemath.vasp_bands`, `curvemath.vasp_band_dos`. |
| `stats` | 16 | Hypothesis, reliability & multivariate stats: `stats.normality`, `stats.outlier`, `stats.anova_oneway`, `stats.anova_twoway`, `stats.nonparametric`, `stats.paired_plot`, `stats.bland_altman`, `stats.passing_bablok`, `stats.weibull`, `stats.probability_plot`, `stats.kaplan_meier`, `stats.roc`, `stats.pca`, `stats.correlation`, `stats.clustering`, `stats.confidence_ellipse`. |
| `digitizer` | 1 | Raster plot extraction: `digitizer.extract`. |

---

## 5. Key Automation Workflows

### Self-Discovery (`app.describe_api`) & UI Style Switching (`app.set_ui_style`)
Query exact parameter schemas, types, enum choices, defaults, and Python SDK examples live from the running server, or switch between **`GUI 1.0.0`** (`gui_1_0_0`) and Ribbon UI (`torigraph`) without overwriting persisted settings (`persist=False`):
```python
import torigraph as tg

with tg.connect() as app:
    graph_api = app.describe_api(domain="graph")
    fit_schema = app.describe_api("analysis.fit_nonlinear")
    app.set_ui_style("gui_1_0_0", persist=False)
```

### Atomic Single-Round-Trip Pipelines (`app.batch`)
`app.batch(atomic=True, stop_on_error=True, defer_replot=True)` executes a sequence of commands in one RPC round-trip with `$prev.<key>` and `$steps[i].<key>` token interpolation, coalesced undo/replot, and automatic workspace snapshot rollback if any step fails:
```python
with app.batch(atomic=True, defer_replot=True) as b:
    tbl = app.create_table(rows=3, cols=2, name="Tensile")
    tbl.set_data_dict({"Strain": [0.0, 0.1, 0.2], "Stress": [0.0, 210.0, 415.0]})
    g = app.plot_xy(tbl, "Strain", ["Stress"], style="line")
    g.apply_style_preset("lab_slide_83mm")
```
*(Read-only queries like `get_*`, `list_*`, `describe_api`, and `to_python_script` cannot be recorded inside a deferred `with app.batch():` block.)*

### Layout Inspection & Self-Healing (`g.inspect()`, `g.auto_layout()`)
`g.inspect(include_ticks=True, diagnose=True)` returns layer, canvas, legend, marker, and tick bounding boxes along with deterministic diagnostic warnings:
- `DISABLED_AXIS_HAS_TITLE_OR_CURVE`
- `TICK_LABEL_COLLISION`
- `EMPTY_CURVE`
- `CURVE_CLIPPED_BY_AXIS`
- `NONPOSITIVE_DATA_ON_LOG_AXIS`
- `LEGEND_OVERLAPS_DATA`
- `CALLOUT_CLIPPED_BY_CANVAS`
- `CALLOUT_OVERLAPS_LEGEND`
- `CALLOUT_OVERLAPS_DATA`
- `PANEL_CANVAS_SIZE_MISMATCH`

Calling `g.auto_layout()` runs a 5-stage deterministic solver (`pad_fraction=0.05`, `allow_page_resize=True`, `allow_tick_rotation=True`, `allow_outside_legend=True`, `max_passes=3`) to fix clipped curves, panel mismatches, tick collisions, and legend/callout overlaps.

### Reproducible Code Generation (`g.to_python_script()`)
`g.to_python_script(path=None, embed_data="inline", standalone=True)` (RPC `graph.to_python`) generates a runnable Python script using `import torigraph as tg` that reproduces the graph's data (`inline`, `csv`, or `reference`), styles, axes, layers, insets, reference lines, and annotations.

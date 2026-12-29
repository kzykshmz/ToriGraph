# Python API reference

**English** | [日本語](API.ja.md)

All methods of the Python SDK `torigraph`, grouped by purpose. To get started see [Python SDK](README.en.md); for the meaning of settings see the [cheat sheet](../docs/cheatsheet.md).

**How to read the tables**

- `app` is what `tg.launch()` returns, `tbl` is a table, `g` a graph, `m` a matrix and `wb` a workbook.
- `name=value` shows the default. An argument without a value is either required or chosen for you when you leave it out. Pass everything after `*` as `name=value`.
- The small text under each name is the RPC name, which also works as `app.call("RPC name", ...)`.
- For types and allowed values, ask `app.describe_api("graph.set_axis")`.

**Contents**

- [Project and settings](#project-and-settings)
- [Tables](#tables)
- [Workbooks and sheets](#workbooks-and-sheets)
- [Matrices](#matrices)
- [Plotting](#plotting)
- [Graph settings and export](#graph-settings-and-export)
- [Fitting and peaks](#fitting-and-peaks)
- [Signal processing](#signal-processing)
- [Curve maths and materials analysis](#curve-maths-and-materials-analysis)
- [Statistics](#statistics)
- [Gadgets and digitizer](#gadgets-and-digitizer)
- [GUI inspection](#gui-inspection)
- [Methods without an RPC](#methods-without-an-rpc)
- [Notes](#notes)
- [Old names](#old-names)

## Project and settings

| Method | What it does |
|---|---|
| `app.ping()`<br><sub>ping</sub> | Check that ToriGraph answers. |
| `app.info()`<br><sub>app.info</sub> | Return ToriGraph version, PID, language, active endpoint, window count, and method count. |
| `app.supported_methods()`<br><sub>app.supported_methods</sub> | List of RPC names. |
| `app.describe_api(method, *, domain)`<br><sub>app.describe_api</sub> | Look up arguments, types, defaults and examples of a method or a domain. `aliases` lists the other argument names that are accepted. |
| `app.new_project(*, force)`<br><sub>app.new_project</sub> | Reset the workspace in-place to a clean empty project. |
| `app.batch(commands, *, stop_on_error=True, atomic=True, defer_replot=True, raise_on_error=True)`<br><sub>app.batch</sub> | Run several operations in one go and roll back on error (`with app.batch():`). |
| `app.open_project(path, append=False, *, force)`<br><sub>app.open_project</sub> | Open a .sciprj/.sciprj.gz project (or append it as a subfolder when `append=True`; an untitled project then stays untitled). |
| `app.save_project(path, compress=False, *, snapshot=False)`<br><sub>app.save_project</sub> | Save the current project to .sciprj or gzip-compressed .sciprj.gz. A read-only file is not overwritten, and a worksheet of more than 25,000,000 cells cannot be saved (error). |
| `app.import_csv(path, separator, skip_lines=0, header, with_comments=False, name, *, encoding="auto", units_row, numeric=True, strip_spaces=True, simplify_spaces)`<br><sub>app.import_csv</sub> | Read CSV, text, `.xy`, `.ras` or `.uxd`. Encoding, separator, names, unit row and comment row are detected. A first row that starts with a date or time is data; use `header=True` if it holds names. `encoding`: `auto`, `utf-8`, `shift_jis`, `utf-16`. |
| `app.import_opj(path, codec)`<br><sub>app.import_opj</sub> | Read an `.opj` or `.opju` project; from `.opju` only worksheets and matrices. The result of an `.opju` import has `skipped_graphs`, `skipped_matrices`, `skipped_datasets` and `warnings`. `codec` (such as `"Shift-JIS"`) applies to texts that are not valid UTF-8. |
| `app.import_xlsx(path, sheet, *, workbook=True)`<br><sub>app.import_xlsx</sub> | Read an Excel workbook (Excel is not needed). |
| `app.list_sample_datasets(category)`<br><sub>app.list_sample_datasets</sub> | List the sample data sets. |
| `app.load_sample_dataset(dataset_id, *, id, name, auto_plot=True, plot, preset)`<br><sub>app.load_sample_dataset</sub> | Load a sample data set and plot it if wanted. |
| `app.list_windows(window_type)`<br><sub>app.list_windows</sub> | List the open windows. |
| `app.window_info(name)`<br><sub>app.window_info</sub> | Return detailed serialized metadata for a named window. |
| `app.activate_window(name)`<br><sub>app.activate_window</sub> | Bring a window to the front. |
| `app.rename_window(name, new_name, *, old_name)`<br><sub>app.rename_window</sub> | Rename an existing window (ASCII letters, digits, '-' and '_'). |
| `app.close_window(name)`<br><sub>app.close_window</sub> | Close and delete a named window without confirmation prompts. |
| `app.clone_window(name, new_name)`<br><sub>app.clone_window</sub> | Duplicate an existing Table, Matrix, or Graph window. |
| `app.set_language(language, *, lang)`<br><sub>app.set_language</sub> | Switch UI/translation language between Japanese ('ja') and English ('en'). `language`: `ja`, `en`. |
| `app.get_language()`<br><sub>app.get_language</sub> | Return active application language ('ja' or 'en'). |
| `app.set_recalc_mode(mode="auto")`<br><sub>app.set_recalc_mode</sub> | Set column/analysis recalculation mode ('auto', 'manual', or 'disabled'). `mode`: `auto`, `manual`, `disabled`. |
| `app.recalculate()`<br><sub>app.recalculate</sub> | Evaluate all dirty column formulas and registered analysis links. |
| `app.undo(window, *, graph, table, matrix)`<br><sub>app.undo</sub> | Undo. One call of a method is one step; `app.batch` counts one step per command. A graph window that the call opened stays. Without a window, the latest operations are undone in order. |
| `app.redo(window, *, graph, table, matrix)`<br><sub>app.redo</sub> | Redo what was undone. |
| `app.set_focus_hud(enabled=True)`<br><sub>app.set_focus_hud</sub> | Enable, disable, or toggle the floating canvas Focus HUD. |
| `app.get_focus_hud()`<br><sub>app.get_focus_hud</sub> | Query whether the Focus HUD is enabled. |
| `app.set_workspace_mode(mode)`<br><sub>app.set_workspace_mode</sub> | Switch workspace layout mode ('tabs', 'split', or 'mdi'). `mode`: `tabs`, `split`, `mdi`. |
| `app.get_ui_style()`<br><sub>app.get_ui_style</sub> | Return the active GUI style ('torigraph' or 'origin'). |
| `app.set_ui_style(style, *, persist=False)`<br><sub>app.set_ui_style</sub> | Change the interface (`gui_1_0_0` or `torigraph`). |
| `app.list_style_presets()`<br><sub>app.list_style_presets</sub> | List the style presets and their contents. |
| `app.save_style_preset(id, name, *, page_width_mm, page_height_mm, keep_aspect_ratio, target_dpi, margin_px, frame_preset, axis_line_width, minor_tick_len, major_tick_len, font_family, axis_title_pt, tick_label_pt, legend_pt, bold_title, bold_tick, bold_legend, curve_width, symbol_size, legend_frame, format_isij_unit_slash, large_slide_layout, slide_paste_percent, min_curve_width=2, min_symbol_size=7)`<br><sub>app.save_style_preset</sub> | Create or update your own preset. |
| `app.delete_style_preset(id, *, reset=False)`<br><sub>app.delete_style_preset</sub> | Delete your own preset; `reset=True` restores a built-in one. |
| `app.check_updates(feed_url, include_prerelease=False)`<br><sub>app.check_updates</sub> | Check for a newer version. |
| `app.list_actions(filter, *, filter_text)`<br><sub>app.list_actions</sub> | List menu commands and shortcuts. |
| `app.trigger_action(name, checked)`<br><sub>app.trigger_action</sub> | Run a view or toggle command from the menus. |
| `app.call("app.grab_gui_diagnostic", path=…, width=…, height=…, ribbon_tab=…, show_explorer=…, expand_inspector=…, inspector_tab=…, scroll_inspector=…, focus_hud=…, workspace_mode=…, dock_explorer=…, explorer_width=…, focus_table_drawer=…, check_all_tabs=…)`<br><sub>app.grab_gui_diagnostic</sub> | Save an image and the geometry of the main window. `workspace_mode`: `tabs`, `split`, `mdi`; `dock_explorer`: `left`, `right`, `bottom`. |

## Tables

| Method | What it does |
|---|---|
| `app.create_table(rows, cols, name, *, col_names, columns, designations, data, units, long_names, comments, include_index)`<br><sub>table.create</sub> | Create a table. Data can be given: `create_table({"x": [...], "y": [...]}, name="Data")`. |
| `tbl.info()`<br><sub>table.get_info</sub> | Return worksheet dimensions, column names, modes, plot designations, long names, and units. |
| `tbl.resize(rows, cols)`<br><sub>table.resize</sub> | Resize worksheet row count and/or column count. |
| `tbl.add_column(name, plot_designation="Y", mode, data, *, units, long_name)`<br><sub>table.add_column</sub> | Append a new column with optional metadata and initial values. `plot_designation`: `X`, `Y`, `Z`, `xErr`, `yErr`, `Label`, `None`; `mode`: `numeric`, `text`, `datetime`. |
| `tbl.remove_column(col)`<br><sub>table.remove_column</sub> | Remove a column by 0-based index or name. |
| `tbl.set_column(col, values, mode, *, data, units, long_name, plot_designation)`<br><sub>table.set_column_data</sub> | Write data to one column (`None` and NaN become empty cells). |
| `tbl.get_column(col, *, compact=False, include_masked=True, start_row, end_row)`<br><sub>table.get_column_data</sub> | Read the values of a column. With `include_masked=False` masked cells are `None`, like empty ones. |
| `tbl.set_data_dict(data, meta, units, long_names, comments, designations, column_order, *, columns, include_index)`<br><sub>table.set_data_dict</sub> | Write several columns at once. |
| `tbl.paste_tsv(text, *, header, separator, encoding="auto", units_row, numeric=True, start_row=0, start_col=0, tsv)`<br><sub>table.paste_tsv</sub> | Paste TSV / CSV text or the clipboard. Without `header`, a first row of numbers is data and a first row of words gives the names. |
| `tbl.set_cell(row, col, value)`<br><sub>table.set_cell</sub> | Write one cell. |
| `tbl.get_cell(row, col)`<br><sub>table.get_cell</sub> | Read one cell. |
| `tbl.set_meta(col, *, name, long_name, units, comment, plot_designation, mode, numeric_format, precision)`<br><sub>table.set_column_meta</sub> | Change name, Long Name, units, comment and role of a column. |
| `tbl.set_meta(col, *, name, long_name, units, comment, plot_designation, mode, numeric_format, precision)`<br><sub>table.set_col_metadata</sub> | Alias of `table.set_column_meta`. |
| `tbl.get_meta(col)`<br><sub>table.get_column_meta</sub> | Return column metadata (name, mode, plot_designation, long_name, units, comment, formula). |
| `tbl.set_formula(col, formula, recalculate=True)`<br><sub>table.set_formula</sub> | Set a column formula and calculate it. A formula may use earlier rows of its own column, as in `cell("Sum", i-1)`; any other reference to itself leaves the values as they were and is reported in `formula_error`. |
| `tbl.recalculate(col)`<br><sub>table.recalculate</sub> | Recalculate one or all formula columns in the worksheet. |
| `tbl.mask_rows(rows, col, *, start_row, end_row)`<br><sub>table.mask_rows</sub> | Mask outlier rows so fits and statistics exclude them without deleting data. |
| `tbl.unmask_rows(rows, col)`<br><sub>table.unmask_rows</sub> | Unmask specified rows (or all rows if omitted). |
| `tbl.clear_masks(col)`<br><sub>table.clear_masks</sub> | Clear all row masks on one column or the entire table. |
| `tbl.get_masked_rows(col)`<br><sub>table.get_masked_rows</sub> | Return 0-based indices of masked rows in a column. |
| `tbl.sort(by_col, ascending=True, separately=False, *, by, only_column)`<br><sub>table.sort</sub> | Sort the entire worksheet (or a single column) by a leading column. |
| `tbl.stats(col, ignore_masked=True)`<br><sub>table.column_stats</sub> | Compute descriptive statistics (n, mean, sd, se, min, q1, median, q3, iqr, max, sum) per column. |
| `tbl.row_stats(rows, *, start_row, end_row)`<br><sub>table.row_stats</sub> | Compute descriptive statistics for each row across all numeric columns, X included. |
| `tbl.export_csv(path, separator=",", with_labels=True, with_comments=False, *, header)`<br><sub>table.export_csv</sub> | Export worksheet contents to an RFC 4180 UTF-8 CSV or TSV file. With `separator=" "` empty cells are written as `nan` or `""`. |
| `tbl.to_matrix(name)`<br><sub>table.to_matrix</sub> | Convert to a matrix (invalid cells become NaN). |

## Workbooks and sheets

| Method | What it does |
|---|---|
| `app.new_workbook(name, sheets=1, *, tables)`<br><sub>workbook.create</sub> | Create a workbook, or group existing tables with `tables=`. |
| `app.list_workbooks()`<br><sub>workbook.list</sub> | List workbooks with their sheets (table names, tab labels) and the visible sheet. |
| `wb.add_sheet(name, *, index=-1, activate=True)`<br><sub>workbook.add_sheet</sub> | Add a new empty sheet (worksheet table '<book>_<name>') to a workbook. |
| `wb.attach(table, *, index=-1)`<br><sub>workbook.attach_sheet</sub> | Move an existing stand-alone worksheet of the same folder into a workbook. |
| `app.call("workbook.detach_sheet", table=…)`<br><sub>workbook.detach_sheet</sub> | Take a sheet out of its workbook; it becomes a stand-alone worksheet. |
| `wb.set_current(table)`<br><sub>workbook.set_current</sub> | Show the given sheet in the workbook window (the sheet tab is selected). |
| `wb.move_sheet(table, index)`<br><sub>workbook.move_sheet</sub> | Move a sheet tab to a new position (0 = first). |
| `wb.rename_sheet(table, name)`<br><sub>workbook.rename_sheet</sub> | Rename a sheet (graphs and column formulas follow the new table name). |
| `wb.rename(new_name)`<br><sub>workbook.rename</sub> | Rename a workbook (the sheets keep their table names, so references stay valid). |
| `app.call("workbook.delete_sheet", table=…)`<br><sub>workbook.delete_sheet</sub> | Delete a sheet (worksheet table) from its workbook. |
| `wb.ungroup()`<br><sub>workbook.ungroup</sub> | Dissolve a workbook: every sheet becomes a stand-alone worksheet. |

## Matrices

| Method | What it does |
|---|---|
| `app.create_matrix(rows=32, cols=32, name, x_min=0.0, x_max=1.0, y_min=0.0, y_max=1.0, *, values, data)`<br><sub>matrix.create</sub> | Create a matrix; a 2D array can be given. |
| `m.info()`<br><sub>matrix.get_info</sub> | Return matrix dimensions, physical coordinate bounds, and value range. |
| `m.set_coordinates(x_min, x_max, y_min, y_max)`<br><sub>matrix.set_coordinates</sub> | Set physical X and Y coordinate bounds of the matrix. |
| `m.set_data(data, *, rows_2d)`<br><sub>matrix.set_data</sub> | Write the values from a 2D array. |
| `m.get_data()`<br><sub>matrix.get_data</sub> | Read the values as a 2D array. |
| `m.set_formula(formula)`<br><sub>matrix.set_formula</sub> | Fill the matrix with f(x, y, i, j). |
| `m.transpose()`<br><sub>matrix.transpose</sub> | Transpose the matrix in-place. |
| `m.invert()`<br><sub>matrix.invert</sub> | Invert a square matrix in place. |
| `m.determinant()`<br><sub>matrix.determinant</sub> | Determinant of a square matrix. |
| `m.flip(mode="h", *, direction)`<br><sub>matrix.flip</sub> | Mirror or rotate matrix ('h', 'v', 'rot90_cw', 'rot90_ccw'). `mode`: `h`, `v`, `rot90_cw`, `rot90_ccw`. |
| `m.fft2d(inverse=False, shift=True, *, shift_center)`<br><sub>matrix.fft2d</sub> | Compute 2D FFT (or inverse 2D FFT) into a new matrix. The result is a dictionary; `app.matrix(r["name"])` is the new matrix. |
| `m.filter2d(method="gaussian", sigma=1.2, radius=1, in_place=True, plot_heatmap=False)`<br><sub>matrix.filter2d</sub> | Apply 2D image/surface filter ('gaussian', 'median', 'laplacian', 'sobel', 'planar_tilt'). `method`: `gaussian`, `median`, `laplacian`, `sobel`, `planar_tilt`. `laplacian` sharpens: each value becomes z + `sigma` × (z − mean of its 4 neighbours). The `radius` of `median` is 1 to 64. |
| `m.analyze_2d_peaks(prominence, max_peaks=10, graph, *, min_prominence)`<br><sub>matrix.analyze_2d_peaks</sub> | Find 2D local maxima and fit 2D Gaussian centers, amplitudes, FWHMs, and volumes. `prominence` is a fraction (0 to 1) of the Z range, 0.1 if not given. |
| `m.to_table(name)`<br><sub>matrix.to_table</sub> | Convert matrix into a numeric worksheet Table (preserving NaN cells as invalid). |

## Plotting

| Method | What it does |
|---|---|
| `app.plot_xy(table, x_col, y_cols, y_err_col, x_err_col, style="line_symbol", graph_name, *, x, y, y_err, y_err_cols, title, xlabel, ylabel, xlim, ylim, color, lw, ls, marker, ms, bar_gap, symbol_skip)`<br><sub>plot.xy</sub> | XY graph; choose the type with `style`. `style`: `line`, `scatter`, `line_symbol`, `spline`, `vertical_bars`, `horizontal_bars`, `area`, `vertical_steps`, `horizontal_steps`, `drop_lines`. `xlim` and `ylim` are `(min, max)` and stay when the data change; see [Axis ranges](#axis-ranges). |
| `app.plot_stacked_bars(table, x_col, y_cols, horizontal=False, bar_gap=25, graph_name, *, percent_100=False, legend=True, y_err_col, y_err_cols)`<br><sub>plot.stacked_bars</sub> | Stacked bars. `percent_100=True` draws shares on an axis of 0 to 100 %, with the legend to the right of the frame. Otherwise the value axis is extended to make room for the legend, and only a large legend goes outside; set the range you want with `g.set_axis`. `y_err_cols` is a list with one error column (or `None`) per series. |
| `g.add_curve(table, y_col, x_col, style="line_symbol", right_axis=False, layer, *, color, lw, ls, marker, ms, symbol_skip)`<br><sub>plot.add_curve</sub> | Add a curve; `right_axis=True` uses the right Y axis (not possible when a colour bar is there). |
| `g.remove_curve(curve, layer)`<br><sub>plot.remove_curve</sub> | Remove a curve from a graph layer by title or 0-based index. |
| `g.add_error_bars(table_or_err_col, curve, err_col, direction="y", *, table, layer)`<br><sub>plot.add_error_bars</sub> | Add error bars from a numeric column. `direction`: `x`, `y`. |
| `app.plot_double_y(table, x_col, y1_col, y2_col, graph_name, *, y_left_col, y_right_col)`<br><sub>plot.double_y</sub> | Create a dual-Y-axis plot with left and right Y curves. |
| `app.plot_waterfall(table, x_col, y_cols, y_offset_pct=15.0, x_offset_pct=0.0, normalize=False, graph_name, *, offset_x, offset_y)`<br><sub>plot.waterfall</sub> | Offset (waterfall) graph of several curves. |
| `app.plot_histogram(table, cols, graph_name, *, stacked, bins, bin_size, bin_min, bin_max, overlay_pdf, col)`<br><sub>plot.histogram</sub> | Histogram; `overlay_pdf=True` or `"normal"` adds a normal curve, `"lognormal"` a log-normal one. The curve follows the data. Without `cols`: see [Which columns are drawn](#which-columns-are-drawn). |
| `app.plot_box(table, cols, graph_name, *, notched, whisker_mode, show_points)`<br><sub>plot.box</sub> | Create a statistical box-and-whisker plot across one or more columns. `whisker_mode`: `1.5iqr`, `sd`, `se`, `minmax`, `p5_95`, `p10_90`, `p1_99`. Without `cols`: see [Which columns are drawn](#which-columns-are-drawn). |
| `app.plot_violin(table, cols, show_points=True, graph_name)`<br><sub>plot.violin</sub> | Create a kernel-density violin plot across numeric columns. Without `cols`: see [Which columns are drawn](#which-columns-are-drawn). |
| `app.plot_pareto(table, col, value_col, *, category_col, graph_name)`<br><sub>plot.pareto</sub> | Create a sorted Pareto bar + cumulative percentage curve chart with category X labels. |
| `app.plot_qq(table, col, graph_name)`<br><sub>plot.qq</sub> | Create a Normal Q-Q probability plot for a numeric column. |
| `app.plot_pie(table, col, graph_name, *, label_col)`<br><sub>plot.pie</sub> | Create a 2D pie chart from positive numeric values. |
| `app.plot_vectors(table, cols, y_col, u_col, v_col, *, x_col, mode="xyxy", graph_name, color, lw, head_length, head_angle)`<br><sub>plot.vectors</sub> | Create a 2D vector field plot ('xyxy' endpoints or 'xyam' angle/magnitude). `mode`: `xyxy`, `xyam`. |
| `app.plot_ternary(table, a_col=0, b_col=1, c_col=2, *, cols, graph_name)`<br><sub>plot.ternary</sub> | Create a ternary composition plot from three columns (A + B + C). |
| `app.plot_polar(table, theta_col=0, r_cols, *, theta_in_radians=False, degrees, graph_name, r_col, theta, r, radians, style="line", color, lw)`<br><sub>plot.polar</sub> | Create a 2D polar coordinate plot (theta, r) with circular radial & angular grid rings. |
| `app.plot_function(formula, x_min=0.0, x_max=10.0, points=200, graph_name, *, type, variable, graph)`<br><sub>plot.function</sub> | Plot an analytical 2D function f(x), parametric [x(t), y(t)], or polar r(t). `type`: `normal`, `parametric`, `polar`. |
| `app.plot_matrix(matrix, style="colormap", graph_name, *, palette="viridis", colormap, levels, use_colormap_pen, show_colorbar=True, colorbar_title)`<br><sub>plot.matrix</sub> | Plot a matrix or a 2D array as a colormap heatmap, contour map, or grayscale image. `style`: `colormap`, `contour`, `grayscale`. |
| `app.plot_3d_matrix(matrix, style="surface", graph_name)`<br><sub>plot.3d_matrix</sub> | Create an interactive 3D surface/mesh/bars plot from a Matrix. `style`: `surface`, `wireframe`, `hidden_line`, `bars`, `scatter`. |
| `app.plot_3d_xyz(table, x_col=0, y_col=1, z_col=2, style="scatter", graph_name)`<br><sub>plot.3d_xyz</sub> | Create a 3D XYZ scatter, trajectory, bar, or ribbon plot from worksheet columns. A ribbon is a band of constant width that shows `z_col` against `x_col`; `y_col` is not used. `style`: `scatter`, `trajectory`, `bars`, `ribbon`. |
| `app.plot_3d_function(formula, x_min=-5.0, x_max=5.0, y_min=-5.0, y_max=5.0, graph_name, *, z_min, z_max)`<br><sub>plot.3d_function</sub> | 3D surface of z = f(x, y). |
| `app.plot_color_scatter(table, x, y, z, *, size, palette, reverse, z_min, z_max)`<br><sub>plot.color_scatter</sub> | Scatter plot coloured by a Z column. `z_min` or `z_max` can be given alone. |
| `app.plot_histogram_cumulative(table, col, *, bin_width, begin)`<br><sub>plot.histogram_cumulative</sub> | Histogram with the cumulative percentage. |
| `app.plot_density2d(table, x, y, *, bins_x, bins_y, width_x, width_y, log, palette, plot)`<br><sub>plot.density2d</sub> | 2D histogram for scatter data with many points. |
| `app.plot_pole_figure(table, alpha, beta, intensity, *, matrix, projection, mrd, alpha_from_rim, beta_zero_top, clockwise, rd, grid, levels, palette, label, plot)`<br><sub>plot.pole_figure</sub> | XRD pole figure (Schmidt or Wulff projection). `projection`: `schmidt`, `wulff`, `equal-area`, `equal-angle`; `rd`: `top`, `right`. |

## Graph settings and export

| Method | What it does |
|---|---|
| `g.info()`<br><sub>graph.get_info</sub> | Return semantic summary of graph page, layers, axes, curves, spectrograms, and reference lines. |
| `g.inspect(*, include_ticks=True, diagnose=True)`<br><sub>graph.inspect</sub> | Detailed geometry and layout warnings. In `tick_labels`, `""` is a label that is not drawn for lack of room, and a date of two lines has a line break. |
| `g.add_layer(*, x, y, width, height)`<br><sub>graph.add_layer</sub> | Add a new 2D plot layer to a MultiLayer graph window (returns 0-based layer index). |
| `g.remove_layer(layer)`<br><sub>graph.remove_layer</sub> | Remove a 0-based layer from a MultiLayer graph (requires >= 2 layers). |
| `g.add_linked_layer(link_x=True, right_y=False, *, link_y, parent_layer, x_formula="x", y_formula="y")`<br><sub>graph.add_linked_layer</sub> | Add an overlay layer with linked axes, for example a °C axis on top. |
| `g.add_inset(x_min, x_max, y_min, y_max, *, show_connectors=True, source_layer, rel_x, rel_y, rel_w, rel_h)`<br><sub>graph.add_inset_layer</sub> | Add an inset that shows a zoomed range. |
| `g.add_inset(x_min, x_max, y_min, y_max, *, show_connectors=True, source_layer)`<br><sub>graph.add_inset</sub> | Alias of `graph.add_inset_layer`. |
| `g.arrange_layers(rows, cols, *, row_spacing, col_spacing, left_margin, right_margin, top_margin, bottom_margin, share_x, share_y, fit)`<br><sub>graph.arrange_layers</sub> | Arrange the panels in rows × columns. `share_x=True` gives the panels of a column one common X range, `share_y=True` those of a row one common Y range. This range does not follow later changes in the data; set it with `set_axis`. |
| `app.merge_graphs(graphs, rows=0, cols=0, *, name, panel_labels=True, close_sources)`<br><sub>graph.merge_graphs</sub> | Combine several graphs into one figure. `rows` or `cols` alone is enough. |
| `g.set_page_size(width, height, unit="mm", dpi=300, *, page_view, zoom, frame_width, frame_height)`<br><sub>graph.set_page_size</sub> | Set physical journal figure dimensions (mm, cm, inch, or px) and export DPI. `unit`: `mm`, `cm`, `inch`, `px`. `frame_width` and `frame_height` also fix the size of the frame around the plot; they are always in mm (5 to 1000). The frame is drawn smaller if the page has no room for the labels. |
| `g.fit_page_to_layers(margin_px)`<br><sub>graph.fit_page_to_layers</sub> | Resize the page to tightly wrap all layers. |
| `g.fit_layers_to_page()`<br><sub>graph.fit_layers_to_page</sub> | Refit all primary layers into the current physical page dimensions. |
| `g.apply_style_preset(preset)`<br><sub>graph.apply_style_preset</sub> | Apply a style preset. `preset`: `isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`. |
| `g.apply_frame_preset(preset="box_inward", layer)`<br><sub>graph.apply_frame_preset</sub> | Choose the frame (`box_inward`, `box_plain`, `open_l`, `zero_crossed`). `preset`: `box_inward`, `box`, `box_plain`, `open_l`, `top_right_off`, `zero_crossed`. |
| `g.set_aspect_ratio(enabled=True, ratio=1.0, *, keep)`<br><sub>graph.set_aspect_ratio</sub> | Fix the width-to-height ratio of the frame. It is kept when axes, titles or the legend change; the frame gets smaller if they need more room. `g.set_aspect_ratio(False)` lets the frame fill the page. |
| `g.copy_format(layer)`<br><sub>graph.copy_format</sub> | Copy the format of a graph or of one layer. |
| `g.paste_format(layer, scopes)`<br><sub>graph.paste_format</sub> | Paste copied graph formatting onto another graph window; layer=N pastes onto that layer only. `scopes`: `fonts`, `colors`, `frame`, `dimensions` (these four if not given), `scales`, `breaks` (with reference lines), `all`. |
| `g.batch_clone(tables, *, x_col, y_cols)`<br><sub>graph.batch_clone</sub> | Make the same graph from other tables. Columns are matched by name. Curves without a column, and results of the original data, are left out with a warning. |
| `g.set_title(title, *, font_size, color, layer)`<br><sub>graph.set_title</sub> | Set or clear the title. |
| `g.set_axis(axis="x", *, layer, min, max, lim, step, scale, title, categories, font_family, font_size, title_font_size, numbers_font_size, tick_font_size, ticks_inward, show_backbone, show_labels, show_ticks, unit_format, tick_format, precision, label_rotation, divide_by, prefix, suffix, inverted, enabled, axes_linewidth, ticks_linewidth, minor_ticks, backbone_visible, color, axis_color, title_color, numbers_color, rotation)`<br><sub>graph.set_axis</sub> | Set title, range, ticks and number format of an axis. `axis`: `x`, `y`, `top`, `right`; `scale`: `linear`, `log10`; `unit_format`: `paren`, `slash`, `bracket`; `tick_format`: `auto`, `f`, `e`, `superscript`. `label_rotation` fixes the angle of the labels in degrees; with `0` category names stay level, and some are left out if there is no room. |
| `g.set_category_labels(axis_or_labels, labels_arg, *, axis, labels, layer)`<br><sub>graph.set_category_labels</sub> | Assign discrete text category tick labels at integer coordinates 1..N on a graph axis. `axis`: `x`, `y`, `top`, `right`. |
| `g.sync_axis_color(axis="right", curve, layer, *, reset)`<br><sub>graph.sync_axis_color</sub> | Give an axis the colour of a curve. `axis`: `x`, `y`, `top`, `right`. |
| `g.set_axis_break(axis="x", *, enabled=True, start, end, position_pct=0.5, log_before, log_after, layer)`<br><sub>graph.set_axis_break</sub> | Leave out a middle range of an axis. `axis`: `x`, `y`, `top`, `right`. |
| `g.step_zoom_history(delta=-1, layer, *, direction)`<br><sub>graph.step_zoom_history</sub> | Step backward or forward through interactive/RPC axis zoom history. `direction`: `back`, `forward`. |
| `g.add_reference_line(value=0.0, orientation="horizontal", label, *, stat_mode, color="#1E66B8", style="dash", width=1.5, layer)`<br><sub>graph.add_reference_line</sub> | Add a horizontal or vertical constant/statistical reference line. `orientation`: `horizontal`, `vertical`; `style`: `solid`, `dash`, `dot`, `dashdot`. `stat_mode`: `constant`, `mean`, `median`, `mean+sd`, `mean-sd`, `sd`, `min`, `max`; other than `constant`, the line follows the first visible curve and `value` is not used. |
| `g.remove_reference_line(index=0, *, layer)`<br><sub>graph.remove_reference_line</sub> | Remove a single reference line by 0-based index from a layer. |
| `g.clear_reference_lines(*, include_bands=False, layer)`<br><sub>graph.clear_reference_lines</sub> | Clear all reference lines on a graph layer. |
| `g.add_shaded_band(x, y_low, y_high, *, label, color="#1E66B8", alpha=55, layer)`<br><sub>graph.add_shaded_band</sub> | Shade a band between two limits. |
| `g.set_grid(*, x_major, y_major, x_minor, y_minor, color, layer)`<br><sub>graph.set_grid</sub> | Configure major and minor X/Y grid lines. |
| `g.set_curve_style(curve_index=0, *, curve, color, line_width, linewidth, lw, line_style, linestyle, ls, alpha, symbol_type, symbol_style, marker, symbol_size, markersize, ms, symbol_skip, symbol_hollow, symbol_fill, visible, y_axis, fill_area, bar_gap, bar_offset, label, layer)`<br><sub>graph.set_curve_style</sub> | Change colour, line, symbol and opacity of a curve. `y_axis="right"` moves the curve and its error bars to the right axis. `line_style`: `-`, `--`, `:`, `-.`, `solid`, `dash`, `dot`, `dashdot`, `none`; `symbol_style`: `o`, `s`, `^`, `v`, `<`, `>`, `D`, `x`, `+`, `*`, `h`, `none`. |
| `g.set_curve_visible(curve=0, visible=True, layer)`<br><sub>graph.set_curve_visible</sub> | Show or hide a curve without deleting it. |
| `g.move_curve(from_index_or_curve, to_index_or_direction="up", layer, *, curve, direction, from_index, to_index)`<br><sub>graph.move_curve</sub> | Change the drawing order (`up`, `down`, `top`, `bottom`). |
| `g.set_stack_offsets(mode, y_offset_pct=15.0, x_offset_pct=0.0, normalize=False, layer, *, y_offset, x_offset, auto_waterfall, y_gap_pct, x_gap_pct, reset=False)`<br><sub>graph.set_stack_offsets</sub> | Shift the curves from each other (in %); `reset=True` removes the shift. Analyses use the original data; `g.info()` gives the limits as shown. |
| `g.apply_series_scheme(scheme="bw_hollow_filled", layer, *, group_size)`<br><sub>graph.apply_series_scheme</sub> | Apply a set of colours and symbols to all curves. `scheme`: `okabe_ito`, `bw_hollow_filled`, `blue_red_hollow`, `muted_categorical`, `cool_to_warm`, `viridis`, `origin_classic`. |
| `g.apply_palette(palette="okabe_ito", layer, gradient, *, sequential, apply_to_symbols=True)`<br><sub>graph.apply_palette</sub> | Change the colours of the curves. `palette`: `okabe_ito`, `Okabe-Ito`, `Paul Tol Bright`, `Paul Tol Muted`, `ISIJ Monochrome`, `Nature NPG`, `Science AAAS`, `Viridis`, `Plasma`, `Inferno`, `Cividis`, `CoolWarm`. |
| `g.set_colorbar(palette, z_min, z_max, title, show_contour_lines, levels, *, reverse, use_colormap_pen, log, cell_blocks, layer)`<br><sub>graph.set_colorbar</sub> | Colour map, range, contours and colour bar of a heat map. `z_min` or `z_max` can be given alone. `palette`: `viridis`, `plasma`, `inferno`, `magma`, `cividis`, `jet`, `coolwarm`, `bwr`, `grayscale`. |
| `g.set_legend(*, position, visible, columns, font_size, frame, framed, text, layer, x, y)`<br><sub>graph.set_legend</sub> | Position, columns, font size and frame of the legend. `position`: `auto`, `avoid_data`, `top_right`, `top_left`, `bottom_right`, `bottom_left`, `top_center`, `bottom_center`, `outside_right` (widens the page of a single graph when it is too narrow for the legend). |
| `g.auto_place_legend(margin_px=12, layer, *, position)`<br><sub>graph.auto_place_legend</sub> | Put the legend where it does not cover data. |
| `g.set_panel_labels(enabled=True, placement="outside_top_left", pattern="(%a)", font_pt=0, *, position)`<br><sub>graph.set_panel_labels</sub> | Add panel labels (a), (b), … `placement`: `outside_top_left`, `inside_top_left`. |
| `g.apply_square_frame()`<br><sub>graph.apply_square_frame</sub> | Make the frames square. |
| `app.drop_columns(table, columns, x_column, graph, layer, right_y=False, replace=False, *, cols)`<br><sub>graph.drop_columns</sub> | Add table columns to an existing graph. |
| `g.add_text(text, x, y, *, font_size=11, color="#000000", frame, angle, layer)`<br><sub>graph.add_text</sub> | Add text at axis coordinates. `x`, `y` is the top left corner of the text. `angle` turns the text counterclockwise, in degrees; `x`, `y` is then the top left corner of the box around the turned text. |
| `g.add_arrow(x1, y1, x2, y2, *, color="#000000", width=1, style="solid", end_arrow=True, start_arrow, head_length=9, head_angle=28, layer)`<br><sub>graph.add_arrow</sub> | Add an arrow or a line at axis coordinates. |
| `g.remove_marker(marker_id, *, kind, index, clear_all=False, layer, all)`<br><sub>graph.remove_marker</sub> | Remove text or arrows. `kind`: `text`, `arrow`, `line`, `all`. |
| `g.mask_region(x_min, x_max, y_min, y_max, curve, unmask=False, *, mask, layer)`<br><sub>graph.mask_region</sub> | Mask or unmask the points in a range. |
| `g.clear_masks(curve, layer)`<br><sub>graph.clear_masks</sub> | Clear all masked points on one curve or all curves on a layer. |
| `g.export(path, dpi, transparent=False, *, format, quality)`<br><sub>graph.export</sub> | Save as PNG, TIFF, JPEG, BMP, PDF, SVG or EMF. The extension decides the format; another or a missing one is an error. `dpi` is 36 to 2400, and an image can have at most 200 million pixels. |
| `g.copy_image(dpi=300)`<br><sub>graph.copy_image</sub> | Copy rendered graph raster image to the system clipboard. |
| `g.copy_ole(*, preset, active_layer_only=False)`<br><sub>graph.copy_ole</sub> | Copy as an editable object for PowerPoint and Word. |
| `g.export_ole(emf_path, *, dpi=300, include_base64, skip_project_stream, ole_path, preset, active_layer_only, embed_scope="graph")`<br><sub>graph.export_ole</sub> | Write the editable object and its EMF preview to files. `embed_scope`: `graph`, `project`. |
| `g.auto_layout(*, pad_fraction=0.05, allow_outside_legend=True, allow_page_resize=True, allow_tick_rotation=True, max_passes=3, dry_run)`<br><sub>graph.auto_layout</sub> | Fix margins, tick labels and overlaps. |
| `g.auto_layout(*, pad_fraction=0.05, allow_outside_legend=True, allow_page_resize=True, allow_tick_rotation=True, max_passes=3, dry_run)`<br><sub>graph.fix_layout</sub> | Alias of `graph.auto_layout`. |
| `g.to_python_script(output_path, *, standalone=True, embed_data="inline", path)`<br><sub>graph.to_python</sub> | Write Python code that redraws the graph. `embed_data`: `inline`, `csv`, `reference`. |
| `g.set_3d_options(*, title, title_color, title_font_size, colormap, palette, reverse_colormap, from_color, to_color, x_rotation, y_rotation, z_rotation, zoom, orthogonal, style, coord_style, axes_labels, x_scale, y_scale, z_scale, scale, x_range, y_range, z_range, resolution, legend, transparency, mesh_line_width, smooth_mesh)`<br><sub>graph.set_3d_options</sub> | Camera angles, zoom and title of a 3D graph. `zoom=1` shows the whole box, `zoom=2` twice that. The box keeps its shape when you change a range. `x_range`, `y_range` and `z_range` take `[min, max]`, which stays when the data change, or `"auto"`, which follows the data. |
| `g.add_error_band(curve, err, *, err_minus, table, alpha, layer)`<br><sub>graph.add_error_band</sub> | Shade an error band, also asymmetric. |
| `g.rebuild_density2d(*, layer)`<br><sub>graph.rebuild_density2d</sub> | Count a 2D histogram again from its source. |

## Fitting and peaks

| Method | What it does |
|---|---|
| `app.list_fit_models(category)`<br><sub>analysis.list_fit_models</sub> | List the built-in fit functions. |
| `app.fit_linear(*, graph, curve, table, x_col, y_col, x_min, x_max, plot_curve, fit_label, weighting, scale_errors, apparent, weight_col, conf_band, pred_band, conf_level=0.95)`<br><sub>analysis.fit_linear</sub> | Linear fit, with weights if wanted. `n` in the result is the number of points used. `weighting`: `none`, `instrumental`, `direct`, `statistical`, `proportional`, `variance`, `dataset`. |
| `app.fit_york(table, x_col, y_col, x_err_col, y_err_col, *, graph)`<br><sub>analysis.fit_york</sub> | Linear fit with errors in both X and Y (York). |
| `app.fit_polynomial(order=2, *, weighting, weight_col, scale_errors, graph, curve, table, x_col, y_col, plot_curve=True, fit_label, show_legend=False, conf_band, pred_band, conf_level=0.95)`<br><sub>analysis.fit_polynomial</sub> | Polynomial fit; needs at least `order` + 1 different X values. `weighting`: `none`, `instrumental`, `direct`, `statistical`, `proportional`, `variance`, `dataset`. `show_legend=True` writes the equation on the graph. |
| `app.fit_nonlinear(model, *, formula, param_names, graph, curve, table, x_col, y_col, init_params, bounds, fixed, x_min, x_max, max_iter, tolerance, points, weighting, weight_col, scale_errors, algorithm, constraints, conf_band, pred_band, conf_level=0.95, bootstrap=0, plot_curve, fit_label)`<br><sub>analysis.fit_nonlinear</sub> | Nonlinear fit with either `model` or `formula`. `bootstrap=200` adds confidence intervals from 200 resamples. `weighting`: `none`, `instrumental`, `direct`, `statistical`, `proportional`, `variance`, `dataset`. `fixed=["y0"]` or `fixed={"y0": True}` keeps a parameter at its value in `init_params`. `algorithm`: `lm`, `lm_unscaled`, `simplex`. |
| `app.fit_global(*, graph, curves, model, formula, param_names, shared_params, max_iter=200, tolerance=0.0001)`<br><sub>analysis.fit_global</sub> | Fit several curves with shared parameters. A name in `shared_params` that the model does not have is an error. |
| `app.fit_piecewise(segments=2, *, graph, curve, table, x_col, y_col, annotate=True)`<br><sub>analysis.fit_piecewise</sub> | Piecewise linear fit; the break points are found for you. |
| `app.fit_robust(method="bisquare", *, graph, curve, table, x_col, y_col, plot_curve=True, annotate=True)`<br><sub>analysis.fit_robust</sub> | Linear fit that resists outliers (`huber`, `bisquare`, `theil_sen`, `siegel`). |
| `app.fit_quantile(tau=0.5, *, graph, curve, table, x_col, y_col, plot_curve=True, annotate)`<br><sub>analysis.fit_quantile</sub> | Quantile regression. |
| `app.fit_logistic(table, x_col, y_col, *, x_cols, plot=True)`<br><sub>analysis.fit_logistic</sub> | Binary logistic regression. If the predictors separate the two groups completely, `converged` is `False` and the coefficients have no meaning. An odds ratio per unit of X that is too large or too small for a number is `None`; `notes` says so, and a smaller unit of X helps. |
| `app.fit_mlr(table, x_cols, y_col, *, plot_diagnostics=False)`<br><sub>analysis.fit_mlr</sub> | Multiple linear regression with VIF. Predictors that the data cannot tell apart are named in `notes`; their errors are `None`. |
| `app.fit_implicit_odr(shape, x_col, y_col, *, table, model, graph, curve, formula, param_names, initial_values, max_iter=150, tolerance=1e-6, plot_curve=True)`<br><sub>analysis.fit_implicit_odr</sub> | Geometric fit of a circle, an ellipse or F(x, y) = 0. `model`: `circle`, `ellipse`, `superellipse`, `custom` (with `formula` and `param_names`). Starting values are estimated from the data; set them with `initial_values={"a": 1.0}` when `r["converged"]` is `False`. |
| `app.fit_surface_3d(*, matrix, table, x_col, y_col, z_col, model="gaussian2d", formula, grid_side=40)`<br><sub>analysis.fit_surface_3d</sub> | Fit a surface z = f(x, y). `model`: `plane`, `paraboloid`, `gaussian2d`, `lorentzian2d`, `custom`. |
| `app.compare_models(*, models, graph, curve, table, x_col, y_col)`<br><sub>analysis.compare_models</sub> | Compare models by AICc, BIC and F-test. A model with more parameters than points comes last, with the reason and without a rank. With 1000 points or more, a model that hardly improves any more is given up as not converged. |
| `app.compare_datasets(*, graph, model="ExpDec1", curves)`<br><sub>analysis.compare_datasets</sub> | Test whether curves share the same parameters. |
| `app.analyze_peaks(*, graph, curve, table, profile="Gauss", peak_count, baseline="linear", voigt_mu, pearson_m, tail_tau, plot_components=True)`<br><sub>analysis.analyze_peaks</sub> | Subtract a baseline and separate peaks. `profile`: `Gauss`, `GaussAmp`, `Lorentz`, `PseudoVoigt`, `Voigt`, `PearsonVII`, `BiGaussian`, `EMG`, `LogNormal`, `DoniachSunjic`; `baseline`: `none`, `constant`, `linear`, `als`, `anchors`. `voigt_mu` (`PseudoVoigt`, `Voigt`) and `pearson_m` (`PearsonVII`) fix the peak shape, which is fitted when they are not given. `tail_tau` is the tail of `EMG`; it is not fitted, and is half the typical peak width when not given. `shape_fixed` in the result tells you whether the shape was fixed. `baseline` of each entry in `peaks` is the height of the baseline under that peak. |
| `app.batch_peaks(table, x_col, y_cols, *, graph, profile="Gauss", baseline="linear")`<br><sub>analysis.batch_peaks</sub> | Separate peaks in many Y columns. The shape of `PseudoVoigt`, `Voigt` and `PearsonVII` is fitted for each column. |

## Signal processing

| Method | What it does |
|---|---|
| `app.smooth(method="savgol", *, graph, curve, table, x_col, y_col, window, poly_order, span, lambda_, sigma, lambda=100)`<br><sub>signal.smooth</sub> | Smoothing (`savgol`, `fft`, `average`, `median`, `lowess`, `whittaker`, `gaussian`). `sigma` of `gaussian` is in points; without `window` it reaches 4 `sigma` to each side. |
| `app.savgol_derivative(*, order=1, window=9, poly_order=3, graph, curve)`<br><sub>signal.savgol_derivative</sub> | Savitzky-Golay derivative (1st to 3rd). |
| `app.fft(*, graph, curve, table, real_col, imag_col, sampling, inverse, normalize, shift)`<br><sub>signal.fft</sub> | 1D FFT or inverse FFT. |
| `app.fft_filter(*, filter_type="lowpass", cutoff=1, high_cutoff, graph)`<br><sub>signal.fft_filter</sub> | FFT filter (`lowpass`, `highpass`, `bandpass`, `bandblock`). The mean of the data is kept unless `keep_dc=False`. |
| `app.iir_filter(*, design="butterworth", mode="lowpass", order=4, cutoff=10, cutoff_high, high_cutoff, zero_phase=True, ripple_db=1, graph)`<br><sub>signal.iir_filter</sub> | Zero-phase IIR filter (Butterworth, Bessel, Chebyshev). `design`: `butterworth`, `chebyshev1`, `bessel`; `mode`: `lowpass`, `highpass`, `bandpass`, `bandstop`. The cutoff is in 1/(unit of X), that is Hz for seconds and kHz for ms, and must lie between one millionth of the sampling rate and just below half of it. |
| `app.stft(*, window_size=64, overlap, hop_size, graph)`<br><sub>signal.stft</sub> | Short-time Fourier transform. Neighbouring windows overlap by 75 % unless you say otherwise. |
| `app.envelope(*, graph, curve)`<br><sub>signal.envelope</sub> | Upper and lower envelope: mean ± amplitude. |
| `app.wavelet_cwt(*, scales=32, wavelet="morlet", graph)`<br><sub>signal.wavelet_cwt</sub> | Compute Morlet Continuous Wavelet Transform scalogram. `wavelet`: `morlet`, `ricker`. |
| `app.wavelet_denoise(*, levels=4, graph)`<br><sub>signal.wavelet_denoise</sub> | Perform Haar/Daubechies wavelet soft-threshold denoising. |
| `app.welch_psd(*, segment_len=128, graph)`<br><sub>signal.welch_psd</sub> | Estimate power spectral density via Welch overlapped periodograms. |
| `app.coherence(table, x_col, y1_col, y2_col, *, graph, curve_a, curve_b, segment_len=128)`<br><sub>signal.coherence</sub> | Cross-correlation and coherence of two signals. |
| `app.decimate(*, factor=4, graph)`<br><sub>signal.decimate</sub> | Anti-aliased signal downsampling/decimation by an integer factor. |
| `app.fsd(*, gamma=5, k=1.8, smoothing, graph)`<br><sub>signal.fsd</sub> | Fourier self-deconvolution for overlapping bands. `gamma` is the line width to remove, in X units (above 0); `k` is the narrowing factor (1 to 4). The older `smoothing` sets `k` to 1/`smoothing`, at most 4. |

## Curve maths and materials analysis

| Method | What it does |
|---|---|
| `app.curve_eval(graph_or_op, curve_a, curve_b, *, graph, op)`<br><sub>curvemath.eval</sub> | Binary math (+, -, *, /) between two curves interpolated onto a common X grid. If the X ranges do not overlap, `ok` is `False` and `error` says why. `op`: `add`, `sub`, `mul`, `div`. |
| `app.average_curves(graph, *, curves, points, sd_band=True)`<br><sub>curvemath.average_curves</sub> | Mean curve with a ±SD band. The SD is empty where only one curve has data. |
| `app.normalize_curve(*, mode="minmax", ref_x, graph, curve)`<br><sub>curvemath.normalize</sub> | Normalize curve intensities ('max', 'minmax', 'area', 'zscore', 'ref_x'). `mode`: `max`, `minmax`, `area`, `zscore`, `ref_x`. |
| `app.integrate_curve(graph, curve, *, plot_curve=False, x_min, x_max, method="linear")`<br><sub>curvemath.integrate</sub> | Integrate a curve over a range. `method`: `linear`, `cubic`, `akima`. |
| `app.differentiate_curve(*, graph, curve, x_min, x_max)`<br><sub>curvemath.differentiate</sub> | Derivative dY/dX. |
| `app.interpolate_curve(*, method="linear", points=200, x_min, x_max, graph, curve)`<br><sub>curvemath.interpolate</sub> | Interpolate on an even grid (`linear`, `spline`, `akima`). |
| `app.subtract_line(*, x1, y1, x2, y2, graph, curve, in_place)`<br><sub>curvemath.subtract_line</sub> | Subtract a line through two points. |
| `app.intersections(graph, curve_a, curve_b, *, mark=True)`<br><sub>curvemath.intersections</sub> | Intersections of two curves. |
| `app.lookup_xy(*, x, y, graph, curve)`<br><sub>curvemath.lookup_xy</sub> | Read Y at a given X, or X at a given Y. If X turns back (a loop), `y` is `None` and `y_values` has one value per branch. |
| `app.polygon_area(*, graph, curve)`<br><sub>curvemath.polygon_area</sub> | Area enclosed by a loop. |
| `app.fill_between(graph, curve_a, curve_b, *, color="#1E66B8", alpha=55)`<br><sub>curvemath.fill_between</sub> | Shade the region between two curves on a graph layer. The band follows the data. |
| `app.analyze_tensile(graph, curve, *, table, x_col, y_col, offset=0.002, strain_in_percent, elastic_min, elastic_max, plot_construction=True, add_callout=True, create_true_stress_table=False)`<br><sub>curvemath.offset_yield</sub> | Tensile test: Young's modulus, 0.2 % proof stress, tensile strength. `offset` is a strain fraction, also for strain in %; `elastic_min` and `elastic_max` are in the units of the X column. |
| `app.arrhenius(table, temp_col, rate_col, *, temp_in_celsius=None, use_1000_over_t=True)`<br><sub>curvemath.arrhenius</sub> | Arrhenius plot and activation energy. `temp_in_celsius=None` takes the unit of the temperature column (kelvin if it has none). |
| `app.tauc(table, x_col, alpha_col, *, y_col=1, direct=True, x_is_wavelength_nm=True)`<br><sub>curvemath.tauc</sub> | Tauc plot and band gap. |
| `app.eis_fit(table, freq_col, z_re_col, z_im_col, *, z_real_col, z_imag_col, model="Randles_CPE", z_imag_negated)`<br><sub>curvemath.eis_fit</sub> | Equivalent circuit fit of impedance data (`Randles`, `Randles_CPE`). Set `z_imag_negated=True` if the column holds −Im(Z). |
| `app.analyze_kissinger(table, rate_col, temp_col, *, heating_rates, peak_temps, rate_in_k_per_hour=False, temp_in_celsius=None, top_axis_in_celsius=True, temp_min, temp_max, y_cols, top_axis_celsius=True, plot=True)`<br><sub>curvemath.kissinger</sub> | Kissinger plot and activation energy (TDS, DSC). `temp_in_celsius=None` takes the unit of the temperature column (degrees Celsius if it has none). |
| `app.analyze_work_hardening(graph, curve, *, table, smooth_window=11, create_plot=True, plot_mode, x_col, y_col)`<br><sub>curvemath.kocks_mecking</sub> | Work-hardening rate, Considère criterion, Hollomon and Voce parameters. `plot_mode`: `considere`, `kocks_mecking`. |
| `app.analyze_xrd(graph, curve, *, wavelength=1.540598, xray_energy_kev, instr_fwhm=0.05, scherrer_k=0.9, crystal_system="fcc", c_over_a, strip_kalpha2=False, add_top_d_axis=True, create_wh_plot=True, table, x_col, y_col, radiation)`<br><sub>curvemath.xrd_analyze</sub> | XRD: crystallite size, Williamson-Hall, indexing, lattice parameter. `crystal_system`: `fcc`, `bcc`, `sc`, `hcp`, `none`. |
| `app.bragg_convert(graph, *, wavelength=1.540598, xray_energy_kev, mode="d_spacing", radiation, values, table, col, out_col, add_top_axis)`<br><sub>curvemath.bragg_convert</sub> | Convert between 2θ, d and q. `mode`: `2theta_to_d`, `d_to_2theta`, `2theta_to_q`, `q_to_2theta`, `d_to_q`, `q_to_d`. |
| `app.plot_vasp_dos(table, energy_col, dos_cols, *, doscar_path, down_dos_cols, fermi_energy=0.0, vertical_energy=False)`<br><sub>curvemath.vasp_dos</sub> | VASP density of states. |
| `app.plot_vasp_bands(table, k_col, band_cols, *, eigenval_path, k_ticks, k_labels, fermi_energy=0.0, e_min=-6.0, e_max=6.0)`<br><sub>curvemath.vasp_bands</sub> | VASP band structure. |
| `app.plot_vasp_band_dos(band_table, dos_table, *, eigenval_path, doscar_path, k_col, band_cols, energy_col, dos_cols, down_dos_cols, k_ticks, k_labels, fermi_energy, e_min=-6, e_max=6)`<br><sub>curvemath.vasp_band_dos</sub> | VASP band structure and density of states side by side. |

## Statistics

| Method | What it does |
|---|---|
| `app.normality(table, col, *, graph)`<br><sub>stats.normality</sub> | Normality tests (Shapiro-Wilk, Anderson-Darling, Kolmogorov-Smirnov). Above 5000 values the p value of Shapiro-Wilk is approximate, so `is_normal` follows Anderson-Darling. |
| `app.outlier(table, col, *, method="grubbs", alpha=0.05, max_outliers=5, mask_outliers)`<br><sub>stats.outlier</sub> | Outlier tests (Grubbs, GESD, Dixon Q). `method`: `grubbs`, `gesd`, `dixon`. |
| `app.anova_oneway(table, cols, *, posthoc="holm", control, graph, add_brackets)`<br><sub>stats.anova_oneway</sub> | One-way ANOVA with multiple comparisons. `posthoc`: `holm`, `bonferroni`, `tukey`, `games_howell`, `dunnett`. |
| `app.anova_twoway(table, factor_a, factor_b, response, *, factor_a_col, factor_b_col, response_col, plot=True)`<br><sub>stats.anova_twoway</sub> | Two-way ANOVA with interaction. When a combination of factors has no data, the main effects use Type II sums of squares, and `p_interaction` is `None` if the interaction cannot be tested. |
| `app.nonparametric(table, cols, *, test, graph, add_brackets)`<br><sub>stats.nonparametric</sub> | Mann-Whitney, Wilcoxon, Kruskal-Wallis or Friedman test. Without `test` (`auto`) normality is checked first, and normal data get a parametric test: Welch t-test, or ANOVA + Tukey for 3 or more groups. `test` in the result names the test used. `test`: `auto`, `mann_whitney`, `wilcoxon`, `kruskal_wallis`, `friedman`. |
| `app.paired_plot(table, col_a, col_b, *, before_col, after_col, wilcoxon)`<br><sub>stats.paired_plot</sub> | Before-after plot of paired samples: a line per pair, the means with their standard error, and the p value of the paired test. |
| `app.bland_altman(table, col_a, col_b)`<br><sub>stats.bland_altman</sub> | Bland-Altman plot. |
| `app.passing_bablok(table, x_col, y_col, *, lambda=1, plot=True)`<br><sub>stats.passing_bablok</sub> | Passing-Bablok and Deming regression, for at most 10,000 rows. `lambda` (Deming) is the error variance of x divided by that of y. |
| `app.weibull(table, col, *, censor_col, three_param, mle, plot, censor_coding)`<br><sub>stats.weibull</sub> | Weibull analysis, also censored or with three parameters. Rows with an empty or unknown status are left out. `censor_coding`: `0` (1 = failed, 0 = censored; used if you leave it out), `1` (0 = failed, 1 = censored). [Example](../docs/features-and-analysis.md#failed-or-censored) |
| `app.probability_plot(table, col, *, distribution="lognormal", position, return_period, plot)`<br><sub>stats.probability_plot</sub> | Lognormal or Gumbel probability plot, for example for maximum defect size. `distribution`: `lognormal`, `gumbel`; `position`: `median`, `mean`, `hazen`, `blom`. |
| `app.kaplan_meier(table, time_col, event_col, *, group_col)`<br><sub>stats.kaplan_meier</sub> | Kaplan-Meier curves and log-rank test. `event_col` holds 1 (event) and 0 (censored), or [words](../docs/features-and-analysis.md#failed-or-censored) such as `failed` and `censored`. |
| `app.roc(table, state_col, score_cols, *, score_col, plot=True)`<br><sub>stats.roc</sub> | ROC curve and AUC. |
| `app.pca(table, cols, *, standardize=True, biplot=True)`<br><sub>stats.pca</sub> | Principal component analysis. |
| `app.correlation(table, cols, *, method="pearson", plot_heatmap=True)`<br><sub>stats.correlation</sub> | Correlation matrix (Pearson or Spearman). `method`: `pearson`, `spearman`. |
| `app.clustering(table, cols, *, k=3, method="kmeans", linkage="ward", plot=True)`<br><sub>stats.clustering</sub> | K-means or hierarchical clustering. `method`: `kmeans`, `hierarchical`; `linkage`: `ward`, `complete`, `average`. |
| `app.confidence_ellipse(graph, *, curve, level=0.95, prediction)`<br><sub>stats.confidence_ellipse</sub> | Draw a confidence or prediction ellipse on a scatter plot. |

## Gadgets and digitizer

| Method | What it does |
|---|---|
| `app.attach_gadget(graph, gadget_type, *, type, curve, x_min, x_max, y_min, y_max)`<br><sub>gadget.attach</sub> | Attach a gadget that reads values in a range. A limit you leave out is the end of the data. |
| `app.set_gadget_roi(graph, *, x_min, x_max, y_min, y_max, x1, x2)`<br><sub>gadget.set_roi</sub> | Move the range or the cursors of the active gadget and calculate again. What you leave out stays where it is. |
| `app.query_gadget(graph, *, create_table)`<br><sub>gadget.query</sub> | Read live metrics from the active gadget on a graph. |
| `app.clear_gadgets(graph)`<br><sub>gadget.clear</sub> | Detach and remove the active gadget from a graph. |
| `app.digitize(path, *, image_path, cal_points, color="#DC1E1E", tolerance=50, samples=100, mode, plot, table_name)`<br><sub>digitizer.extract</sub> | Read data from an image of a graph. |

## GUI inspection

| Method | What it does |
|---|---|
| `app.gui_record_start(path, *, record_hover=False, move_interval_ms=15)`<br><sub>gui.record_start</sub> | Start recording mouse and key operations (password fields are not recorded). |
| `app.gui_record_stop(path, *, include_recording=True)`<br><sub>gui.record_stop</sub> | Stop recording and return or save it. |
| `app.gui_record_status()`<br><sub>gui.record_status</sub> | Report whether an operation recording or replay is running and how many events were recorded. |
| `app.gui_replay(recording, *, path, speed=1.0, max_gap_ms=2000, settle_ms=100, timeout_ms=120000, coords="auto", shortcuts=True, screenshot, screenshot_target="main", check=True)`<br><sub>gui.replay</sub> | Replay a recording. `coords`: `auto`, `pixel`, `relative`. |
| `app.gui_tree(*, target, window, visible_only=True, max_depth=8, max_nodes=400, text_contains, name_contains, class_name)`<br><sub>gui.tree</sub> | List the widgets with name, text and position. |
| `app.gui_click(*, target, object_name, text, window, button="left", double_click=False, mods, x, y, settle_ms=80, timeout_ms=10000)`<br><sub>gui.click</sub> | Click a widget. `button`: `left`, `right`, `middle`. |
| `app.gui_key(*, key, shortcut, text, mods, target, object_name, window, settle_ms=50, timeout_ms=10000)`<br><sub>gui.key</sub> | Press keys or type text. |
| `app.gui_screenshot(path, *, target="main", widget_target)`<br><sub>gui.screenshot</sub> | Save a PNG of the window or a widget. |
| `app.gui_layout_lint(graph, *, auto_adjust=False)`<br><sub>gui.layout_lint</sub> | Check a graph for clipped, overlapping or outside text. |
| `app.gui_ui_lint(window, *, check_mnemonics=True)`<br><sub>gui.ui_lint</sub> | Check widgets for clipped text and duplicate mnemonics. |

## Methods without an RPC

| Method | What it does |
|---|---|
| `app.graph(name)` | Get a graph by name |
| `app.table(name)` | Get a table by name |
| `app.matrix(name)` | Get a matrix by name |
| `app.workbook(name)` | Get a workbook by name |
| `app.plot_bars(...)` | Bar graph (`plot_xy` for bars) |
| `app.plot_heatmap(...)` | Heat map of a matrix or a 2D array |
| `app.to_pptx(path, graphs, ...)` | Create or update a `.pptx` ([arguments](../docs/cheatsheet.md#7-powerpoint)) |
| `g.to_pptx(path, ...)` | The same for one graph |
| `g.isij_style()` / `g.lab_slide_style()` / `g.slide_style()` | Apply the preset `isij_85mm` / `lab_slide_83mm` / `slide_28pt` |
| `g.diagnose_layout()` | Return only the layout warnings |
| `tbl.to_dataframe()` / `tbl.to_numpy()` / `tbl.get_data_dict()` | Get a table as pandas, NumPy or a dictionary |
| `m.to_numpy()` | Get a matrix as NumPy |
| `m.plot_heatmap()` / `m.plot_contour()` / `m.plot_grayscale()` / `m.plot_3d()` | Plot a matrix |
| `app.call(method, **params)` | Call an RPC by its name |
| `app.reconnect()` / `app.close()` | Reconnect / close |

## Notes

### Return values

- Plotting methods return a graph `g`. `plot_vasp_dos`, `plot_vasp_bands` and `plot_vasp_band_dos` return a dictionary of results.
- Fitting and analysis methods return a dictionary. Use `print(r)` to see what is in it.
- If the data do not determine a parameter of a fit, `r["converged"]` is `False`, the error of that parameter is `None` and `r["convergence_message"]` names it.
- With fewer points than parameters, a fit raises `tg.RpcError` or returns `ok=False`.
- When `ok` is `False`, the result says why, in `error` or in a field such as `message`, `notice` or `convergence_message`.
- `fit_linear`, `fit_polynomial`, `fit_nonlinear` and `weibull` say in `r["notes"]` when points were left out. In `analyze_xrd` the notes say why a size or a strain is `None`; in `analyze_kissinger` they say that the activation energy is not positive.
- `None` in place of a statistic comes with a `notice`. In `anova_oneway`, `anova_twoway` and `nonparametric` the statistic is infinite because the values within each group do not vary; in `normality` all values are equal and there is nothing to test; in `kaplan_meier` there is only one group and nothing to compare.

### Which curve is used

- `graph` left out means the active graph, and `curve` left out its first curve. A curve is given by its number (from 0) or its name.
- With `table` in place of `graph`, `curve` is a Y column of the table: its name, or its number among the Y columns (from 0). Left out, the first Y column is used.
- Methods that use several curves at once (`fit_global`, `compare_datasets`, `batch_peaks`, `average_curves`) leave out fit curves and plotted functions unless you name them in `curves`.
- Methods that use two curves (`curve_eval`, `coherence`, `intersections`, `fill_between`) take the first two. If you give only one of the two, the other is its partner.
- When two curves share a Y column but have different X columns, analysis methods stop with an error rather than guess. Plot the one you need in a graph of its own.

### Which columns are drawn

`plot_box`, `plot_violin` and `plot_histogram` without `cols`:

- For data given in the call (a dictionary, a DataFrame), every column is drawn.
- For an existing table, the X column is left out and a `UserWarning` says so. Name it in `cols` to include it.

### Axis ranges

`xlim=(0, 10)` and `ylim=(0, 500)` also work in `plot_stacked_bars`, `plot_double_y` (`ylim`: left axis), `plot_waterfall`, `plot_histogram`, `plot_box`, `plot_violin`, `plot_pareto`, `plot_qq`, `plot_vectors`, `plot_function` and `plot_matrix`. For other graphs use `g.set_axis("x", lim=(0, 10))`.

### What tables accept

- Numbers, text, dates and `None`. `True` and `False` become 1 and 0. For other types you get a `TypeError`; convert a duration first, for example with `values / np.timedelta64(1, "s")`.
- Dates are stored as text, and a text column as X gives evenly spaced points. For a time axis call `tbl.set_meta("Date", mode="datetime")` before plotting.
- New values for a date/time column are read as dates and the column stays date/time. Values that cannot be read become empty cells, and a `UserWarning` names them.
- Two kinds of numbers stand for dates. Column formulas and type conversion count days from 1970-01-01 00:00. A date axis counts Julian days in UTC: `set_axis(min=...)`, reference lines, `major_ticks` and the result sheets of fits and curve operations. `axis = days + 2440587.5 - utc_offset_hours / 24`; in Japan that is `days + 2440587.125`, and local midnight ends in .125. Where the clocks change, use the UTC offset of standard time all year.
- Writing values into a column with a formula removes the formula from the rows you write.
- If a DataFrame has two columns named `A`, the second one becomes `A 1`.

### Errors

| Exception | When |
|---|---|
| `tg.RpcError` | a wrong argument or name, or data that cannot be used. For a wrong column name and the like, `err.available` holds the valid ones. Also when a window cannot be closed or undone because a dialog or menu is open |
| `TypeError`, `ValueError` | a value of a type a table cannot hold, a `to_pptx` path that does not end in `.pptx` |
| `tg.ToriGraphTimeoutError` | no answer in time (120 s by default) |
| `tg.ToriGraphDisconnectedError` | ToriGraph has ended or the connection was lost |
| `tg.BatchReadError` | you tried to read a value inside `with app.batch():` |

A `UserWarning` appears in these cases. The call is carried out all the same.

| Warning | When |
|---|---|
| `'...' was ignored` | ToriGraph does not know the argument, for example because of a typing error. `app.call` also lists it in `param_warnings` of the result |
| `Not plotted: X column ...` | `cols` was left out, see [Which columns are drawn](#which-columns-are-drawn) |
| dates stored as text | X holds such dates in `plot_xy`, `add_curve`, `plot_double_y` or `plot_waterfall` |
| too few data | `plot_3d_matrix` or `plot_3d_xyz` cannot draw anything |

### Warnings of `g.inspect()`

| Warning | Meaning |
|---|---|
| `EMPTY_CURVE` | a curve has no data |
| `CURVE_CLIPPED_BY_AXIS` | a curve goes beyond the axis range |
| `NONPOSITIVE_DATA_ON_LOG_AXIS` | values of 0 or less on a logarithmic axis |
| `TICK_LABEL_COLLISION` | tick labels overlap, or some are not drawn for lack of room |
| `AXIS_TITLE_CLIPPED` | an axis title is longer than its axis or leaves the page |
| `LEGEND_OVERLAPS_DATA`, `CALLOUT_OVERLAPS_DATA`, `CALLOUT_OVERLAPS_LEGEND` | the legend or a text overlaps something |
| `CALLOUT_CLIPPED_BY_CANVAS` | a text is cut off |
| `DISABLED_AXIS_HAS_TITLE_OR_CURVE` | a hidden axis has a title or a curve |
| `PANEL_CANVAS_SIZE_MISMATCH` | panels have different frame sizes |

`g.auto_layout()` fixes most of them.

### What `to_python_script()` does not reproduce

`g.to_python_script("redraw.py")` writes code that redraws the graph. Anything it cannot reproduce is listed at the top of the code as `# Not reproduced: ...`.

- stacked bars, shifted (waterfall) curves
- vector plots, probability scales, custom tick labels
- data labels, pasted images, titles, axes and panels moved by hand, bold or italic text (bold text added with `g.add_text` is kept)
- fill patterns, one-sided error bars, symbols in another colour than their line
- colours and axis ranges of 3D graphs
- the fits and analyses themselves (the drawn curves are redrawn as data)

## Old names

These old names still work but give a `DeprecationWarning`.

| Current name | Old names |
|---|---|
| `app.analyze_kissinger()` | `kissinger`, `kissinger_plot` |
| `app.analyze_tensile()` | `offset_yield` |
| `app.analyze_work_hardening()` | `kocks_mecking` |
| `app.analyze_xrd()` | `xrd_analyze` |
| `app.anova_oneway()` | `anova_one_way` |
| `app.anova_twoway()` | `anova_two_way` |
| `app.arrhenius()` | `arrhenius_plot` |
| `app.auto_layout()` | `fix_layout` |
| `app.clear_gadgets()` | `clear_gadget` |
| `app.confidence_ellipse()` | `add_confidence_ellipse` |
| `app.correlation()` | `correlation_matrix` |
| `app.curve_eval()` | `curve_math`, `eval_curves` |
| `app.digitize()` | `digitize_image`, `extract_digitizer` |
| `app.envelope()` | `hilbert_envelope` |
| `app.fsd()` | `fourier_self_deconvolution` |
| `app.intersections()` | `curve_intersections`, `find_intersections` |
| `app.nonparametric()` | `nonparametric_test` |
| `app.normality()` | `normality_test` |
| `app.outlier()` | `outlier_test` |
| `app.paired_plot()` | `paired_estimation_plot` |
| `app.plot_vasp_band_dos()` | `plot_band_dos`, `vasp_band_dos` |
| `app.plot_vasp_bands()` | `plot_bands`, `vasp_bands` |
| `app.plot_vasp_dos()` | `plot_dos`, `vasp_dos` |
| `app.roc()` | `roc_analysis`, `roc_curve` |
| `app.subtract_line()` | `subtract_straight_line` |
| `app.tauc()` | `tauc_bandgap` |
| `app.to_python_script()` | `export_python_script` |
| `app.weibull()` | `weibull_fit` |
| `g.add_inset()` | `add_inset_layer` |
| `g.analyze_tensile()` | `offset_yield` |
| `g.analyze_work_hardening()` | `kocks_mecking` |
| `g.analyze_xrd()` | `xrd_analyze` |
| `g.auto_layout()` | `fix_layout` |
| `g.clear_gadgets()` | `clear_gadget` |
| `g.info()` | `get_info` |
| `g.set_3d_options()` | `set_options` |
| `m.analyze_2d_peaks()` | `find_2d_peaks` |
| `m.info()` | `get_info` |
| `tbl.get_column()` | `get_col`, `get_column_data` |
| `tbl.get_data_dict()` | `to_dict` |
| `tbl.get_meta()` | `get_column_meta` |
| `tbl.info()` | `get_info` |
| `tbl.set_column()` | `set_col`, `set_column_data` |
| `tbl.set_meta()` | `set_column_meta` |
| `tbl.stats()` | `column_stats` |

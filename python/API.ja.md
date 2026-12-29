# Python API 一覧

[English](API.md) | **日本語**

Python SDK `torigraph` のメソッドを、用途別に並べた一覧です。使い始める方は [Python SDK](README.md) から、設定値の意味は [設定早見表](../docs/cheatsheet.ja.md) からご覧ください。

**表の読み方**

- `app` は `tg.launch()` の戻り値、`tbl` は表、`g` はグラフ、`m` は行列、`wb` はブックです。
- `名前=値` の値は既定値です。値のない引数は、必須か、省くと自動で決まるものです。`*` より後ろは `名前=値` の形で渡します。
- 名前の下の小さな文字は RPC 名です。`app.call("RPC 名", ...)` でも呼べます。
- 引数の型や選べる値は、`app.describe_api("graph.set_axis")` のように調べられます。

**目次**

- [プロジェクトと設定](#プロジェクトと設定)
- [表](#表)
- [ブックとシート](#ブックとシート)
- [行列](#行列)
- [作図](#作図)
- [グラフの調整と書き出し](#グラフの調整と書き出し)
- [フィットとピーク](#フィットとピーク)
- [信号処理](#信号処理)
- [曲線の計算と材料解析](#曲線の計算と材料解析)
- [統計](#統計)
- [ガジェットと画像の読み取り](#ガジェットと画像の読み取り)
- [GUI の検査と操作](#gui-の検査と操作)
- [対応する RPC がないメソッド](#対応する-rpc-がないメソッド)
- [補足](#補足)
- [古い名前](#古い名前)

## プロジェクトと設定

| メソッド | 働き |
|---|---|
| `app.ping()`<br><sub>ping</sub> | 応答を確かめる |
| `app.info()`<br><sub>app.info</sub> | 版、言語、接続先、ウィンドウ数を返す |
| `app.supported_methods()`<br><sub>app.supported_methods</sub> | 使える RPC 名の一覧 |
| `app.describe_api(method, *, domain)`<br><sub>app.describe_api</sub> | メソッドの引数・型・既定値・例を調べる。`aliases` は、引数の別名として使える名前 |
| `app.new_project(*, force)`<br><sub>app.new_project</sub> | 空のプロジェクトにする |
| `app.batch(commands, *, stop_on_error=True, atomic=True, defer_replot=True, raise_on_error=True)`<br><sub>app.batch</sub> | 複数の操作をまとめて実行し、失敗したら元に戻す（`with app.batch():`） |
| `app.open_project(path, append=False, *, force)`<br><sub>app.open_project</sub> | `.sciprj` / `.sciprj.gz` を開く。`append=True` で今のプロジェクトに追加（まだ保存していないプロジェクトは、追加しても無題のまま） |
| `app.save_project(path, compress=False, *, snapshot=False)`<br><sub>app.save_project</sub> | プロジェクトを保存する。読み取り専用のファイルへの上書きと、25,000,000 セルを超えるワークシートの保存はエラーになる |
| `app.import_csv(path, separator, skip_lines=0, header, with_comments=False, name, *, encoding="auto", units_row, numeric=True, strip_spaces=True, simplify_spaces)`<br><sub>app.import_csv</sub> | CSV・テキスト・`.xy`・`.ras`・`.uxd` を読む。文字コード、区切り、列名、単位の行、コメントの行は自動で判定。日付や時刻で始まる 1 行目はデータとして読むので、列名のときは `header=True` を指定する。`encoding`：`auto`、`utf-8`、`shift_jis`、`utf-16` |
| `app.import_opj(path, codec)`<br><sub>app.import_opj</sub> | `.opj` / `.opju` を読む（`.opju` はワークシートと行列だけ）。`.opju` の結果には、取り込まなかったものの数 `skipped_graphs`・`skipped_matrices`・`skipped_datasets` と `warnings` が入る。`codec`（`"Shift-JIS"` など）は、UTF-8 として読めない文字列に使われる |
| `app.import_xlsx(path, sheet, *, workbook=True)`<br><sub>app.import_xlsx</sub> | Excel ブックを読む（Excel は不要） |
| `app.list_sample_datasets(category)`<br><sub>app.list_sample_datasets</sub> | サンプルデータの一覧 |
| `app.load_sample_dataset(dataset_id, *, id, name, auto_plot=True, plot, preset)`<br><sub>app.load_sample_dataset</sub> | サンプルデータを読み、必要なら作図する |
| `app.list_windows(window_type)`<br><sub>app.list_windows</sub> | ウィンドウの一覧 |
| `app.window_info(name)`<br><sub>app.window_info</sub> | ウィンドウの詳しい情報 |
| `app.activate_window(name)`<br><sub>app.activate_window</sub> | ウィンドウを手前に出す |
| `app.rename_window(name, new_name, *, old_name)`<br><sub>app.rename_window</sub> | ウィンドウの名前を変える（英数字、`-`、`_`） |
| `app.close_window(name)`<br><sub>app.close_window</sub> | ウィンドウを確認なしで閉じる |
| `app.clone_window(name, new_name)`<br><sub>app.clone_window</sub> | 表・行列・グラフを複製する |
| `app.set_language(language, *, lang)`<br><sub>app.set_language</sub> | 画面の言語を変える（`ja`、`en`） |
| `app.get_language()`<br><sub>app.get_language</sub> | 今の言語 |
| `app.set_recalc_mode(mode="auto")`<br><sub>app.set_recalc_mode</sub> | 再計算の方式（`auto`、`manual`、`disabled`） |
| `app.recalculate()`<br><sub>app.recalculate</sub> | 古くなった列の式と解析を計算し直す |
| `app.undo(window, *, graph, table, matrix)`<br><sub>app.undo</sub> | 元に戻す。メソッドの呼び出し 1 回が 1 回分（`app.batch` では 1 コマンドごと）。新しく開いたグラフのウィンドウは残る。ウィンドウを省くと、最後の操作から順に戻す |
| `app.redo(window, *, graph, table, matrix)`<br><sub>app.redo</sub> | やり直す |
| `app.set_focus_hud(enabled=True)`<br><sub>app.set_focus_hud</sub> | フォーカス HUD の表示を切り替える |
| `app.get_focus_hud()`<br><sub>app.get_focus_hud</sub> | フォーカス HUD の状態 |
| `app.set_workspace_mode(mode)`<br><sub>app.set_workspace_mode</sub> | ウィンドウの並べ方（`tabs`、`split`、`mdi`） |
| `app.get_ui_style()`<br><sub>app.get_ui_style</sub> | 今の画面スタイル（`origin`、`torigraph`） |
| `app.set_ui_style(style, *, persist=False)`<br><sub>app.set_ui_style</sub> | 画面スタイルを変える（`gui_1_0_0`、`torigraph`） |
| `app.list_style_presets()`<br><sub>app.list_style_presets</sub> | スタイルプリセットの一覧と中身 |
| `app.save_style_preset(id, name, *, page_width_mm, page_height_mm, keep_aspect_ratio, target_dpi, margin_px, frame_preset, axis_line_width, minor_tick_len, major_tick_len, font_family, axis_title_pt, tick_label_pt, legend_pt, bold_title, bold_tick, bold_legend, curve_width, symbol_size, legend_frame, format_isij_unit_slash, large_slide_layout, slide_paste_percent, min_curve_width=2, min_symbol_size=7)`<br><sub>app.save_style_preset</sub> | 自分用のプリセットを作る・更新する |
| `app.delete_style_preset(id, *, reset=False)`<br><sub>app.delete_style_preset</sub> | 自分用のプリセットを消す。`reset=True` で内蔵プリセットを初期値に戻す |
| `app.check_updates(feed_url, include_prerelease=False)`<br><sub>app.check_updates</sub> | 新しい版があるか調べる |
| `app.list_actions(filter, *, filter_text)`<br><sub>app.list_actions</sub> | メニュー項目とショートカットの一覧 |
| `app.trigger_action(name, checked)`<br><sub>app.trigger_action</sub> | 表示・切り替え系のメニュー項目を実行する |
| `app.call("app.grab_gui_diagnostic", path=…, width=…, height=…, ribbon_tab=…, show_explorer=…, expand_inspector=…, inspector_tab=…, scroll_inspector=…, focus_hud=…, workspace_mode=…, dock_explorer=…, explorer_width=…, focus_table_drawer=…, check_all_tabs=…)`<br><sub>app.grab_gui_diagnostic</sub> | ウィンドウの画像と配置情報を保存する。`workspace_mode`：`tabs`、`split`、`mdi`。`dock_explorer`：`left`、`right`、`bottom` |

## 表

| メソッド | 働き |
|---|---|
| `app.create_table(rows, cols, name, *, col_names, columns, designations, data, units, long_names, comments, include_index)`<br><sub>table.create</sub> | 表を作る。`create_table({"x": [...], "y": [...]}, name="Data")` のようにデータも渡せる |
| `tbl.info()`<br><sub>table.get_info</sub> | 行数、列名、役割、単位など |
| `tbl.resize(rows, cols)`<br><sub>table.resize</sub> | 行数・列数を変える |
| `tbl.add_column(name, plot_designation="Y", mode, data, *, units, long_name)`<br><sub>table.add_column</sub> | 列を足す。`plot_designation`：`X`、`Y`、`Z`、`xErr`、`yErr`、`Label`、`None`。`mode`：`numeric`、`text`、`datetime` |
| `tbl.remove_column(col)`<br><sub>table.remove_column</sub> | 列を消す |
| `tbl.set_column(col, values, mode, *, data, units, long_name, plot_designation)`<br><sub>table.set_column_data</sub> | 1 列にデータを書く（`None` と NaN は空欄） |
| `tbl.get_column(col, *, compact=False, include_masked=True, start_row, end_row)`<br><sub>table.get_column_data</sub> | 1 列の値を読む。`include_masked=False` にすると、マスクしたセルも空のセルと同じ `None` になる |
| `tbl.set_data_dict(data, meta, units, long_names, comments, designations, column_order, *, columns, include_index)`<br><sub>table.set_data_dict</sub> | 複数の列を一度に書く |
| `tbl.paste_tsv(text, *, header, separator, encoding="auto", units_row, numeric=True, start_row=0, start_col=0, tsv)`<br><sub>table.paste_tsv</sub> | TSV / CSV の文字列、またはクリップボードを貼る。`header` を省くと、数値だけの 1 行目はデータ、語の並ぶ 1 行目は列名になる |
| `tbl.set_cell(row, col, value)`<br><sub>table.set_cell</sub> | 1 つのセルに書く |
| `tbl.get_cell(row, col)`<br><sub>table.get_cell</sub> | 1 つのセルを読む |
| `tbl.set_meta(col, *, name, long_name, units, comment, plot_designation, mode, numeric_format, precision)`<br><sub>table.set_column_meta</sub> | 列の名前、ロングネーム、単位、コメント、役割を変える |
| `tbl.set_meta(col, *, name, long_name, units, comment, plot_designation, mode, numeric_format, precision)`<br><sub>table.set_col_metadata</sub> | `table.set_column_meta` の別名 |
| `tbl.get_meta(col)`<br><sub>table.get_column_meta</sub> | 列の名前、単位、役割、式などを読む |
| `tbl.set_formula(col, formula, recalculate=True)`<br><sub>table.set_formula</sub> | 列に式を入れて計算する。`cell("Sum", i-1)` のように、自分の列の上の行は使える。それ以外の形で自分の列を参照すると、値は変わらず、戻り値の `formula_error` に理由が入る |
| `tbl.recalculate(col)`<br><sub>table.recalculate</sub> | 式の列を計算し直す |
| `tbl.mask_rows(rows, col, *, start_row, end_row)`<br><sub>table.mask_rows</sub> | 行をマスクし、フィットと統計から外す |
| `tbl.unmask_rows(rows, col)`<br><sub>table.unmask_rows</sub> | 行のマスクを外す |
| `tbl.clear_masks(col)`<br><sub>table.clear_masks</sub> | マスクをすべて外す |
| `tbl.get_masked_rows(col)`<br><sub>table.get_masked_rows</sub> | マスクした行の番号 |
| `tbl.sort(by_col, ascending=True, separately=False, *, by, only_column)`<br><sub>table.sort</sub> | 並べ替える |
| `tbl.stats(col, ignore_masked=True)`<br><sub>table.column_stats</sub> | 列の統計量（個数、平均、SD、SE、四分位など） |
| `tbl.row_stats(rows, *, start_row, end_row)`<br><sub>table.row_stats</sub> | 行ごとの統計量。X を含む数値の列をすべて使う |
| `tbl.export_csv(path, separator=",", with_labels=True, with_comments=False, *, header)`<br><sub>table.export_csv</sub> | CSV / TSV に書き出す（UTF-8）。`separator=" "` では、空のセルを `nan` か `""` と書く |
| `tbl.to_matrix(name)`<br><sub>table.to_matrix</sub> | 行列に変換する |

## ブックとシート

| メソッド | 働き |
|---|---|
| `app.new_workbook(name, sheets=1, *, tables)`<br><sub>workbook.create</sub> | ブックを作る。`tables=` で既存の表をまとめる |
| `app.list_workbooks()`<br><sub>workbook.list</sub> | ブックとシートの一覧 |
| `wb.add_sheet(name, *, index=-1, activate=True)`<br><sub>workbook.add_sheet</sub> | 空のシートを足す |
| `wb.attach(table, *, index=-1)`<br><sub>workbook.attach_sheet</sub> | 単独の表をブックに入れる |
| `app.call("workbook.detach_sheet", table=…)`<br><sub>workbook.detach_sheet</sub> | シートを取り出して単独の表にする |
| `wb.set_current(table)`<br><sub>workbook.set_current</sub> | 表示するシートを選ぶ |
| `wb.move_sheet(table, index)`<br><sub>workbook.move_sheet</sub> | シートの順番を変える（0 が先頭） |
| `wb.rename_sheet(table, name)`<br><sub>workbook.rename_sheet</sub> | シートの名前を変える（グラフと式は追従する） |
| `wb.rename(new_name)`<br><sub>workbook.rename</sub> | ブックの名前を変える |
| `app.call("workbook.delete_sheet", table=…)`<br><sub>workbook.delete_sheet</sub> | シートを消す |
| `wb.ungroup()`<br><sub>workbook.ungroup</sub> | ブックを解いて、全シートを単独の表にする |

## 行列

| メソッド | 働き |
|---|---|
| `app.create_matrix(rows=32, cols=32, name, x_min=0.0, x_max=1.0, y_min=0.0, y_max=1.0, *, values, data)`<br><sub>matrix.create</sub> | 行列を作る。2 次元配列も渡せる |
| `m.info()`<br><sub>matrix.get_info</sub> | 大きさ、座標範囲、値の範囲 |
| `m.set_coordinates(x_min, x_max, y_min, y_max)`<br><sub>matrix.set_coordinates</sub> | X・Y の座標範囲を決める |
| `m.set_data(data, *, rows_2d)`<br><sub>matrix.set_data</sub> | 値を書く |
| `m.get_data()`<br><sub>matrix.get_data</sub> | 値を読む |
| `m.set_formula(formula)`<br><sub>matrix.set_formula</sub> | 式 f(x, y, i, j) で値を埋める |
| `m.transpose()`<br><sub>matrix.transpose</sub> | 転置する |
| `m.invert()`<br><sub>matrix.invert</sub> | 逆行列にする（正方行列） |
| `m.determinant()`<br><sub>matrix.determinant</sub> | 行列式 |
| `m.flip(mode="h", *, direction)`<br><sub>matrix.flip</sub> | 反転・回転（`h`、`v`、`rot90_cw`、`rot90_ccw`） |
| `m.fft2d(inverse=False, shift=True, *, shift_center)`<br><sub>matrix.fft2d</sub> | 2 次元 FFT・逆 FFT。結果は新しい行列に入る。戻り値は辞書で、`app.matrix(r["name"])` でその行列を開く |
| `m.filter2d(method="gaussian", sigma=1.2, radius=1, in_place=True, plot_heatmap=False)`<br><sub>matrix.filter2d</sub> | 2 次元フィルタ（`gaussian`、`median`、`laplacian`、`sobel`、`planar_tilt`）。`laplacian` は鮮鋭化で、各値を z + `sigma` ×（z − 上下左右 4 点の平均）にする。`median` の `radius` は 1〜64 |
| `m.analyze_2d_peaks(prominence, max_peaks=10, graph, *, min_prominence)`<br><sub>matrix.analyze_2d_peaks</sub> | 2 次元のピークを探し、ガウス関数でフィットする。`prominence` は Z の範囲に対する割合（0〜1）で、省くと 0.1 |
| `m.to_table(name)`<br><sub>matrix.to_table</sub> | 表に変換する |

## 作図

| メソッド | 働き |
|---|---|
| `app.plot_xy(table, x_col, y_cols, y_err_col, x_err_col, style="line_symbol", graph_name, *, x, y, y_err, y_err_cols, title, xlabel, ylabel, xlim, ylim, color, lw, ls, marker, ms, bar_gap, symbol_skip)`<br><sub>plot.xy</sub> | XY グラフ。種類は `style` で選ぶ。`style`：`line`、`scatter`、`line_symbol`、`spline`、`vertical_bars`、`horizontal_bars`、`area`、`vertical_steps`、`horizontal_steps`、`drop_lines`。`xlim` と `ylim` は `(最小, 最大)` で指定し、データを変えても残る（[軸の範囲](#軸の範囲)） |
| `app.plot_stacked_bars(table, x_col, y_cols, horizontal=False, bar_gap=25, graph_name, *, percent_100=False, legend=True, y_err_col, y_err_cols)`<br><sub>plot.stacked_bars</sub> | 積み上げ棒。`percent_100=True` で 100 % 積み上げになり、軸は 0〜100 %、凡例は枠の右側に付く。それ以外では、凡例の場所を空けるために値の軸が長めになり、大きい凡例だけが枠の外に出る。範囲を決めたいときは `g.set_axis` で指定する。`y_err_cols` には、系列ごとの誤差の列（ないものは `None`）をリストで渡す |
| `g.add_curve(table, y_col, x_col, style="line_symbol", right_axis=False, layer, *, color, lw, ls, marker, ms, symbol_skip)`<br><sub>plot.add_curve</sub> | 既存のグラフに曲線を足す。`right_axis=True` で右 Y 軸（カラーバーが右にあるグラフでは使えない） |
| `g.remove_curve(curve, layer)`<br><sub>plot.remove_curve</sub> | 曲線を消す |
| `g.add_error_bars(table_or_err_col, curve, err_col, direction="y", *, table, layer)`<br><sub>plot.add_error_bars</sub> | 数値の列からエラーバーを付ける。`direction`：`x`、`y` |
| `app.plot_double_y(table, x_col, y1_col, y2_col, graph_name, *, y_left_col, y_right_col)`<br><sub>plot.double_y</sub> | 左右 2 軸のグラフ |
| `app.plot_waterfall(table, x_col, y_cols, y_offset_pct=15.0, x_offset_pct=0.0, normalize=False, graph_name, *, offset_x, offset_y)`<br><sub>plot.waterfall</sub> | 縦にずらして重ねたグラフ |
| `app.plot_histogram(table, cols, graph_name, *, stacked, bins, bin_size, bin_min, bin_max, overlay_pdf, col)`<br><sub>plot.histogram</sub> | ヒストグラム。`overlay_pdf=True` か `"normal"` で正規分布、`"lognormal"` で対数正規分布の曲線を重ねる。曲線はデータに合わせて変わる。`cols` を省いたときは[描かれる列](#描かれる列)を参照 |
| `app.plot_box(table, cols, graph_name, *, notched, whisker_mode, show_points)`<br><sub>plot.box</sub> | 箱ひげ図。`whisker_mode`：`1.5iqr`、`sd`、`se`、`minmax`、`p5_95`、`p10_90`、`p1_99`。`cols` を省いたときは[描かれる列](#描かれる列)を参照 |
| `app.plot_violin(table, cols, show_points=True, graph_name)`<br><sub>plot.violin</sub> | バイオリン図。`cols` を省いたときは[描かれる列](#描かれる列)を参照 |
| `app.plot_pareto(table, col, value_col, *, category_col, graph_name)`<br><sub>plot.pareto</sub> | パレート図 |
| `app.plot_qq(table, col, graph_name)`<br><sub>plot.qq</sub> | 正規 Q-Q プロット |
| `app.plot_pie(table, col, graph_name, *, label_col)`<br><sub>plot.pie</sub> | 円グラフ |
| `app.plot_vectors(table, cols, y_col, u_col, v_col, *, x_col, mode="xyxy", graph_name, color, lw, head_length, head_angle)`<br><sub>plot.vectors</sub> | ベクトル図（`xyxy`：始点と終点、`xyam`：角度と大きさ） |
| `app.plot_ternary(table, a_col=0, b_col=1, c_col=2, *, cols, graph_name)`<br><sub>plot.ternary</sub> | 三角図 |
| `app.plot_polar(table, theta_col=0, r_cols, *, theta_in_radians=False, degrees, graph_name, r_col, theta, r, radians, style="line", color, lw)`<br><sub>plot.polar</sub> | 極座標グラフ |
| `app.plot_function(formula, x_min=0.0, x_max=10.0, points=200, graph_name, *, type, variable, graph)`<br><sub>plot.function</sub> | 関数のグラフ（`f(x)`、媒介変数、極座標）`type`：`normal`、`parametric`、`polar` |
| `app.plot_matrix(matrix, style="colormap", graph_name, *, palette="viridis", colormap, levels, use_colormap_pen, show_colorbar=True, colorbar_title)`<br><sub>plot.matrix</sub> | 行列や 2 次元配列のヒートマップ、等高線、グレースケール。`style`：`colormap`、`contour`、`grayscale` |
| `app.plot_3d_matrix(matrix, style="surface", graph_name)`<br><sub>plot.3d_matrix</sub> | 行列の 3D 曲面・メッシュ・棒。`style`：`surface`、`wireframe`、`hidden_line`、`bars`、`scatter` |
| `app.plot_3d_xyz(table, x_col=0, y_col=1, z_col=2, style="scatter", graph_name)`<br><sub>plot.3d_xyz</sub> | XYZ の 3D 散布図・軌跡・棒・リボン。リボンは `x_col` に対する `z_col` を一定の幅の帯で示し、`y_col` は使わない。`style`：`scatter`、`trajectory`、`bars`、`ribbon` |
| `app.plot_3d_function(formula, x_min=-5.0, x_max=5.0, y_min=-5.0, y_max=5.0, graph_name, *, z_min, z_max)`<br><sub>plot.3d_function</sub> | z = f(x, y) の 3D 曲面 |
| `app.plot_color_scatter(table, x, y, z, *, size, palette, reverse, z_min, z_max)`<br><sub>plot.color_scatter</sub> | Z の値で色を変える散布図。`z_min` と `z_max` は片方だけでも指定できる |
| `app.plot_histogram_cumulative(table, col, *, bin_width, begin)`<br><sub>plot.histogram_cumulative</sub> | 累積 % 付きのヒストグラム |
| `app.plot_density2d(table, x, y, *, bins_x, bins_y, width_x, width_y, log, palette, plot)`<br><sub>plot.density2d</sub> | 2 次元ヒストグラム（点が多い散布図向け） |
| `app.plot_pole_figure(table, alpha, beta, intensity, *, matrix, projection, mrd, alpha_from_rim, beta_zero_top, clockwise, rd, grid, levels, palette, label, plot)`<br><sub>plot.pole_figure</sub> | XRD の極点図。`projection`：`schmidt`、`wulff`、`equal-area`、`equal-angle`。`rd`：`top`、`right` |

## グラフの調整と書き出し

| メソッド | 働き |
|---|---|
| `g.info()`<br><sub>graph.get_info</sub> | ページ、レイヤー、軸、曲線のまとめ |
| `g.inspect(*, include_ticks=True, diagnose=True)`<br><sub>graph.inspect</sub> | 配置の詳細と、重なり・はみ出しなどの警告。`tick_labels` の `""` は場所が足りずに描かれないラベルで、2 行の日付には改行が入る |
| `g.add_layer(*, x, y, width, height)`<br><sub>graph.add_layer</sub> | レイヤーを足す |
| `g.remove_layer(layer)`<br><sub>graph.remove_layer</sub> | レイヤーを消す |
| `g.add_linked_layer(link_x=True, right_y=False, *, link_y, parent_layer, x_formula="x", y_formula="y")`<br><sub>graph.add_linked_layer</sub> | 軸の連動したレイヤーを重ねる（上軸の °C 表示など） |
| `g.add_inset(x_min, x_max, y_min, y_max, *, show_connectors=True, source_layer, rel_x, rel_y, rel_w, rel_h)`<br><sub>graph.add_inset_layer</sub> | 範囲を拡大した挿入図を足す |
| `g.add_inset(x_min, x_max, y_min, y_max, *, show_connectors=True, source_layer)`<br><sub>graph.add_inset</sub> | `graph.add_inset_layer` の別名 |
| `g.arrange_layers(rows, cols, *, row_spacing, col_spacing, left_margin, right_margin, top_margin, bottom_margin, share_x, share_y, fit)`<br><sub>graph.arrange_layers</sub> | パネルを行×列に並べる。`share_x=True` で同じ列の X 軸、`share_y=True` で同じ行の Y 軸の範囲がそろう。後でデータを変えても範囲は変わらないので、必要なら `set_axis` で指定する |
| `app.merge_graphs(graphs, rows=0, cols=0, *, name, panel_labels=True, close_sources)`<br><sub>graph.merge_graphs</sub> | 複数のグラフを 1 枚にまとめる。`rows` か `cols` の片方だけでよい |
| `g.set_page_size(width, height, unit="mm", dpi=300, *, page_view, zoom, frame_width, frame_height)`<br><sub>graph.set_page_size</sub> | ページの大きさと dpi を決める。`unit`：`mm`、`cm`、`inch`、`px`。`frame_width` と `frame_height` でグラフの枠の大きさも決められる（いつも mm、5〜1000）。目盛りや題の場所が足りないときは、小さく描かれる |
| `g.fit_page_to_layers(margin_px)`<br><sub>graph.fit_page_to_layers</sub> | ページをレイヤーに合わせる |
| `g.fit_layers_to_page()`<br><sub>graph.fit_layers_to_page</sub> | レイヤーをページに合わせる |
| `g.apply_style_preset(preset)`<br><sub>graph.apply_style_preset</sub> | スタイルプリセットを当てる。`preset`：`isij_85mm`、`lab_slide_83mm`、`slide_28pt`、`journal_2col_175mm` |
| `g.apply_frame_preset(preset="box_inward", layer)`<br><sub>graph.apply_frame_preset</sub> | 枠の形を選ぶ（`box_inward`、`box_plain`、`open_l`、`zero_crossed`）`preset`：`box_inward`、`box`、`box_plain`、`open_l`、`top_right_off`、`zero_crossed` |
| `g.set_aspect_ratio(enabled=True, ratio=1.0, *, keep)`<br><sub>graph.set_aspect_ratio</sub> | 枠の縦横比を固定する。軸、題、凡例を変えても比は変わらず、場所が足りないときは枠が小さくなる。`g.set_aspect_ratio(False)` で固定をやめ、枠をページいっぱいに広げる |
| `g.copy_format(layer)`<br><sub>graph.copy_format</sub> | 書式をコピーする |
| `g.paste_format(layer, scopes)`<br><sub>graph.paste_format</sub> | 書式を貼り付ける。`scopes`：`fonts`、`colors`、`frame`、`dimensions`（省くとこの 4 つ）、`scales`、`breaks`（基準線も含む）、`all` |
| `g.batch_clone(tables, *, x_col, y_cols)`<br><sub>graph.batch_clone</sub> | 同じ体裁のグラフを、別の表で作る。列は名前で対応させる。対応する列のない曲線と、元のデータの解析結果は除き、警告で知らせる |
| `g.set_title(title, *, font_size, color, layer)`<br><sub>graph.set_title</sub> | グラフの題を付ける・消す |
| `g.set_axis(axis="x", *, layer, min, max, lim, step, scale, title, categories, font_family, font_size, title_font_size, numbers_font_size, tick_font_size, ticks_inward, show_backbone, show_labels, show_ticks, unit_format, tick_format, precision, label_rotation, divide_by, prefix, suffix, inverted, enabled, axes_linewidth, ticks_linewidth, minor_ticks, backbone_visible, color, axis_color, title_color, numbers_color, rotation)`<br><sub>graph.set_axis</sub> | 軸の題、範囲、目盛り、書式を決める。`axis`：`x`、`y`、`top`、`right`。`scale`：`linear`、`log10`。`unit_format`：`paren`、`slash`、`bracket`。`tick_format`：`auto`、`f`、`e`、`superscript`。`label_rotation` でラベルの角度（度）を固定でき、`0` なら項目名は水平のままになる（入りきらない名前は省かれる） |
| `g.set_category_labels(axis_or_labels, labels_arg, *, axis, labels, layer)`<br><sub>graph.set_category_labels</sub> | 目盛りに文字を付ける。`axis`：`x`、`y`、`top`、`right` |
| `g.sync_axis_color(axis="right", curve, layer, *, reset)`<br><sub>graph.sync_axis_color</sub> | 軸の色を曲線に合わせる。`axis`：`x`、`y`、`top`、`right` |
| `g.set_axis_break(axis="x", *, enabled=True, start, end, position_pct=0.5, log_before, log_after, layer)`<br><sub>graph.set_axis_break</sub> | 軸の途中を省く。`axis`：`x`、`y`、`top`、`right` |
| `g.step_zoom_history(delta=-1, layer, *, direction)`<br><sub>graph.step_zoom_history</sub> | 軸の拡大を 1 つ戻す・進める。`direction`：`back`、`forward` |
| `g.add_reference_line(value=0.0, orientation="horizontal", label, *, stat_mode, color="#1E66B8", style="dash", width=1.5, layer)`<br><sub>graph.add_reference_line</sub> | 水平・垂直の基準線を引く。`orientation`：`horizontal`、`vertical`。`style`：`solid`、`dash`、`dot`、`dashdot`。`stat_mode`：`constant`、`mean`、`median`、`mean+sd`、`mean-sd`、`sd`、`min`、`max`。`constant` 以外では、線は最初に表示されている曲線のデータに合わせて動き、`value` は使わない |
| `g.remove_reference_line(index=0, *, layer)`<br><sub>graph.remove_reference_line</sub> | 基準線を 1 本消す |
| `g.clear_reference_lines(*, include_bands=False, layer)`<br><sub>graph.clear_reference_lines</sub> | 基準線をすべて消す |
| `g.add_shaded_band(x, y_low, y_high, *, label, color="#1E66B8", alpha=55, layer)`<br><sub>graph.add_shaded_band</sub> | 帯を塗る |
| `g.set_grid(*, x_major, y_major, x_minor, y_minor, color, layer)`<br><sub>graph.set_grid</sub> | グリッド線の表示 |
| `g.set_curve_style(curve_index=0, *, curve, color, line_width, linewidth, lw, line_style, linestyle, ls, alpha, symbol_type, symbol_style, marker, symbol_size, markersize, ms, symbol_skip, symbol_hollow, symbol_fill, visible, y_axis, fill_area, bar_gap, bar_offset, label, layer)`<br><sub>graph.set_curve_style</sub> | 曲線の色、線、シンボル、不透明度を変える。`y_axis="right"` で、エラーバーと一緒に右軸へ移す。`line_style`：`-`、`--`、`:`、`-.`、`solid`、`dash`、`dot`、`dashdot`、`none`。`symbol_style`：`o`、`s`、`^`、`v`、`<`、`>`、`D`、`x`、`+`、`*`、`h`、`none` |
| `g.set_curve_visible(curve=0, visible=True, layer)`<br><sub>graph.set_curve_visible</sub> | 曲線を隠す・表示する |
| `g.move_curve(from_index_or_curve, to_index_or_direction="up", layer, *, curve, direction, from_index, to_index)`<br><sub>graph.move_curve</sub> | 曲線の重なり順を変える（`up`、`down`、`top`、`bottom`） |
| `g.set_stack_offsets(mode, y_offset_pct=15.0, x_offset_pct=0.0, normalize=False, layer, *, y_offset, x_offset, auto_waterfall, y_gap_pct, x_gap_pct, reset=False)`<br><sub>graph.set_stack_offsets</sub> | 曲線を互いにずらす（単位は %）。`reset=True` で戻す。解析には元のデータを使い、`g.info()` は表示されている範囲を返す |
| `g.apply_series_scheme(scheme="bw_hollow_filled", layer, *, group_size)`<br><sub>graph.apply_series_scheme</sub> | 複数の曲線に色とシンボルの組を当てる。`scheme`：`okabe_ito`、`bw_hollow_filled`、`blue_red_hollow`、`muted_categorical`、`cool_to_warm`、`viridis`、`origin_classic` |
| `g.apply_palette(palette="okabe_ito", layer, gradient, *, sequential, apply_to_symbols=True)`<br><sub>graph.apply_palette</sub> | 配色だけを変える。`palette`：`okabe_ito`、`Okabe-Ito`、`Paul Tol Bright`、`Paul Tol Muted`、`ISIJ Monochrome`、`Nature NPG`、`Science AAAS`、`Viridis`、`Plasma`、`Inferno`、`Cividis`、`CoolWarm` |
| `g.set_colorbar(palette, z_min, z_max, title, show_contour_lines, levels, *, reverse, use_colormap_pen, log, cell_blocks, layer)`<br><sub>graph.set_colorbar</sub> | ヒートマップの配色、範囲、等高線、カラーバー。`z_min` と `z_max` は片方だけでも指定できる。`palette`：`viridis`、`plasma`、`inferno`、`magma`、`cividis`、`jet`、`coolwarm`、`bwr`、`grayscale` |
| `g.set_legend(*, position, visible, columns, font_size, frame, framed, text, layer, x, y)`<br><sub>graph.set_legend</sub> | 凡例の位置、列数、文字、枠。`position`：`auto`、`avoid_data`、`top_right`、`top_left`、`bottom_right`、`bottom_left`、`top_center`、`bottom_center`、`outside_right`（1 枚だけのグラフで紙面が狭いときは、紙面を横に広げる） |
| `g.auto_place_legend(margin_px=12, layer, *, position)`<br><sub>graph.auto_place_legend</sub> | 凡例をデータと重ならない所に置く |
| `g.set_panel_labels(enabled=True, placement="outside_top_left", pattern="(%a)", font_pt=0, *, position)`<br><sub>graph.set_panel_labels</sub> | (a)、(b) などの記号を付ける。`placement`：`outside_top_left`、`inside_top_left` |
| `g.apply_square_frame()`<br><sub>graph.apply_square_frame</sub> | 枠を正方形に揃える |
| `app.drop_columns(table, columns, x_column, graph, layer, right_y=False, replace=False, *, cols)`<br><sub>graph.drop_columns</sub> | 表の列を既存のグラフに足す |
| `g.add_text(text, x, y, *, font_size=11, color="#000000", frame, angle, layer)`<br><sub>graph.add_text</sub> | 文字を置く。`x`、`y` は文字の左上の位置（軸の値）。`angle` は反時計回りの角度（度）で、傾けたときの `x`、`y` は、傾いた文字を囲む四角の左上になる |
| `g.add_arrow(x1, y1, x2, y2, *, color="#000000", width=1, style="solid", end_arrow=True, start_arrow, head_length=9, head_angle=28, layer)`<br><sub>graph.add_arrow</sub> | 矢印・線を引く（位置は軸の値） |
| `g.remove_marker(marker_id, *, kind, index, clear_all=False, layer, all)`<br><sub>graph.remove_marker</sub> | 文字・矢印を消す。`kind`：`text`、`arrow`、`line`、`all` |
| `g.mask_region(x_min, x_max, y_min, y_max, curve, unmask=False, *, mask, layer)`<br><sub>graph.mask_region</sub> | 範囲内のデータ点をマスクする |
| `g.clear_masks(curve, layer)`<br><sub>graph.clear_masks</sub> | マスクを外す |
| `g.export(path, dpi, transparent=False, *, format, quality)`<br><sub>graph.export</sub> | 画像・PDF・SVG・EMF に保存する。形式は拡張子で決まり、対応していない拡張子や拡張子のない名前はエラーになる。`dpi` は 36〜2400 で、画像は 2 億画素まで |
| `g.copy_image(dpi=300)`<br><sub>graph.copy_image</sub> | 画像としてコピーする |
| `g.copy_ole(*, preset, active_layer_only=False)`<br><sub>graph.copy_ole</sub> | PowerPoint・Word 用に編集できる形でコピーする |
| `g.export_ole(emf_path, *, dpi=300, include_base64, skip_project_stream, ole_path, preset, active_layer_only, embed_scope="graph")`<br><sub>graph.export_ole</sub> | 編集できる埋め込みデータと EMF をファイルに書く。`embed_scope`：`graph`、`project` |
| `g.auto_layout(*, pad_fraction=0.05, allow_outside_legend=True, allow_page_resize=True, allow_tick_rotation=True, max_passes=3, dry_run)`<br><sub>graph.auto_layout</sub> | 余白、目盛り、凡例の重なりを自動で直す |
| `g.auto_layout(*, pad_fraction=0.05, allow_outside_legend=True, allow_page_resize=True, allow_tick_rotation=True, max_passes=3, dry_run)`<br><sub>graph.fix_layout</sub> | `graph.auto_layout` の別名 |
| `g.to_python_script(output_path, *, standalone=True, embed_data="inline", path)`<br><sub>graph.to_python</sub> | グラフを描き直す Python コードを作る。`embed_data`：`inline`、`csv`、`reference` |
| `g.set_3d_options(*, title, title_color, title_font_size, colormap, palette, reverse_colormap, from_color, to_color, x_rotation, y_rotation, z_rotation, zoom, orthogonal, style, coord_style, axes_labels, x_scale, y_scale, z_scale, scale, x_range, y_range, z_range, resolution, legend, transparency, mesh_line_width, smooth_mesh)`<br><sub>graph.set_3d_options</sub> | 3D グラフの向き、拡大、題。`zoom=1` で全体が入り、`zoom=2` でその 2 倍になる。範囲を変えても箱の形は変わらない。`x_range`、`y_range`、`z_range` は `[最小, 最大]` か `"auto"` で指定する。`[最小, 最大]` はデータが変わっても残り、`"auto"` はデータに合わせて変わる |
| `g.add_error_band(curve, err, *, err_minus, table, alpha, layer)`<br><sub>graph.add_error_band</sub> | 誤差の帯を付ける（上下で違う値も可） |
| `g.rebuild_density2d(*, layer)`<br><sub>graph.rebuild_density2d</sub> | 2 次元ヒストグラムを数え直す |

## フィットとピーク

| メソッド | 働き |
|---|---|
| `app.list_fit_models(category)`<br><sub>analysis.list_fit_models</sub> | 内蔵フィット関数の一覧 |
| `app.fit_linear(*, graph, curve, table, x_col, y_col, x_min, x_max, plot_curve, fit_label, weighting, scale_errors, apparent, weight_col, conf_band, pred_band, conf_level=0.95)`<br><sub>analysis.fit_linear</sub> | 直線フィット（重み付き可）。結果の `n` は使った点の数。`weighting`：`none`、`instrumental`、`direct`、`statistical`、`proportional`、`variance`、`dataset` |
| `app.fit_york(table, x_col, y_col, x_err_col, y_err_col, *, graph)`<br><sub>analysis.fit_york</sub> | X と Y の両方に誤差がある直線フィット（York） |
| `app.fit_polynomial(order=2, *, weighting, weight_col, scale_errors, graph, curve, table, x_col, y_col, plot_curve=True, fit_label, show_legend=False, conf_band, pred_band, conf_level=0.95)`<br><sub>analysis.fit_polynomial</sub> | 多項式フィット。異なる X の値が `order` + 1 個以上必要。`weighting`：`none`、`instrumental`、`direct`、`statistical`、`proportional`、`variance`、`dataset`。`show_legend=True` でグラフに式を書く |
| `app.fit_nonlinear(model, *, formula, param_names, graph, curve, table, x_col, y_col, init_params, bounds, fixed, x_min, x_max, max_iter, tolerance, points, weighting, weight_col, scale_errors, algorithm, constraints, conf_band, pred_band, conf_level=0.95, bootstrap=0, plot_curve, fit_label)`<br><sub>analysis.fit_nonlinear</sub> | 非線形フィット。`model` か `formula` のどちらかを指定。`bootstrap=200` で、200 回の再抽出による信頼区間も求める。`weighting`：`none`、`instrumental`、`direct`、`statistical`、`proportional`、`variance`、`dataset`。`fixed=["y0"]` か `fixed={"y0": True}` で、パラメーターを `init_params` の値に固定する。`algorithm`：`lm`、`lm_unscaled`、`simplex` |
| `app.fit_global(*, graph, curves, model, formula, param_names, shared_params, max_iter=200, tolerance=0.0001)`<br><sub>analysis.fit_global</sub> | 複数の曲線を、共通のパラメータで同時にフィット。`shared_params` にモデルにない名前を書くとエラーになる |
| `app.fit_piecewise(segments=2, *, graph, curve, table, x_col, y_col, annotate=True)`<br><sub>analysis.fit_piecewise</sub> | 折れ線フィット（折れ点は自動） |
| `app.fit_robust(method="bisquare", *, graph, curve, table, x_col, y_col, plot_curve=True, annotate=True)`<br><sub>analysis.fit_robust</sub> | 外れ値に強い直線フィット（`huber`、`bisquare`、`theil_sen`、`siegel`） |
| `app.fit_quantile(tau=0.5, *, graph, curve, table, x_col, y_col, plot_curve=True, annotate)`<br><sub>analysis.fit_quantile</sub> | 分位点回帰 |
| `app.fit_logistic(table, x_col, y_col, *, x_cols, plot=True)`<br><sub>analysis.fit_logistic</sub> | 二値ロジスティック回帰。2 群が完全に分かれるデータでは `converged` が `False` になり、係数に意味はない。X の 1 単位あたりのオッズ比が数値で表せないほど大きい（小さい）ときは `None` になり、`notes` で知らせる。X をもっと小さい単位にすると求められる |
| `app.fit_mlr(table, x_cols, y_col, *, plot_diagnostics=False)`<br><sub>analysis.fit_mlr</sub> | 重回帰（VIF 付き）。データから区別できない説明変数は `notes` に入り、その誤差は `None` になる |
| `app.fit_implicit_odr(shape, x_col, y_col, *, table, model, graph, curve, formula, param_names, initial_values, max_iter=150, tolerance=1e-6, plot_curve=True)`<br><sub>analysis.fit_implicit_odr</sub> | 円・楕円などの幾何フィット。`model`：`circle`、`ellipse`、`superellipse`、`custom`（`formula` と `param_names` を指定）。初期値はデータから決める。`r["converged"]` が `False` のときは、`initial_values={"a": 1.0}` のように指定する |
| `app.fit_surface_3d(*, matrix, table, x_col, y_col, z_col, model="gaussian2d", formula, grid_side=40)`<br><sub>analysis.fit_surface_3d</sub> | 曲面フィット。`model`：`plane`、`paraboloid`、`gaussian2d`、`lorentzian2d`、`custom` |
| `app.compare_models(*, models, graph, curve, table, x_col, y_col)`<br><sub>analysis.compare_models</sub> | 複数のモデルを AICc・BIC・F 検定で比べる。点よりパラメータが多いモデルは、理由を付けて最後に並び、順位は付かない。1000 点以上のデータでは、ほとんど改善しなくなったモデルを打ち切り、「未収束」とする |
| `app.compare_datasets(*, graph, model="ExpDec1", curves)`<br><sub>analysis.compare_datasets</sub> | 曲線の間でパラメータが同じかを検定する |
| `app.analyze_peaks(*, graph, curve, table, profile="Gauss", peak_count, baseline="linear", voigt_mu, pearson_m, tail_tau, plot_components=True)`<br><sub>analysis.analyze_peaks</sub> | ベースラインを引き、ピークを分離する。`profile`：`Gauss`、`GaussAmp`、`Lorentz`、`PseudoVoigt`、`Voigt`、`PearsonVII`、`BiGaussian`、`EMG`、`LogNormal`、`DoniachSunjic`。`baseline`：`none`、`constant`、`linear`、`als`、`anchors`。`voigt_mu`（`PseudoVoigt`、`Voigt`）と `pearson_m`（`PearsonVII`）はピークの形を固定し、省略すると形もフィットする。`tail_tau` は `EMG` の尾の長さ。フィットはせず、省略すると代表的なピークの幅の半分になる。形を固定したかどうかは、結果の `shape_fixed` で分かる。`peaks` の `baseline` は、そのピークの位置でのベースラインの高さ |
| `app.batch_peaks(table, x_col, y_cols, *, graph, profile="Gauss", baseline="linear")`<br><sub>analysis.batch_peaks</sub> | 複数の Y 列をまとめてピーク分離する。`PseudoVoigt`、`Voigt`、`PearsonVII` の形は、列ごとにフィットする |

## 信号処理

| メソッド | 働き |
|---|---|
| `app.smooth(method="savgol", *, graph, curve, table, x_col, y_col, window, poly_order, span, lambda_, sigma, lambda=100)`<br><sub>signal.smooth</sub> | 平滑化（`savgol`、`fft`、`average`、`median`、`lowess`、`whittaker`、`gaussian`）。`gaussian` の `sigma` は点の数で、`window` を省くと両側 4 `sigma` まで使う |
| `app.savgol_derivative(*, order=1, window=9, poly_order=3, graph, curve)`<br><sub>signal.savgol_derivative</sub> | Savitzky-Golay 微分（1〜3 次） |
| `app.fft(*, graph, curve, table, real_col, imag_col, sampling, inverse, normalize, shift)`<br><sub>signal.fft</sub> | 1 次元 FFT・逆 FFT |
| `app.fft_filter(*, filter_type="lowpass", cutoff=1, high_cutoff, graph)`<br><sub>signal.fft_filter</sub> | FFT フィルタ（`lowpass`、`highpass`、`bandpass`、`bandblock`）。`keep_dc=False` にしない限り、データの平均値は残る |
| `app.iir_filter(*, design="butterworth", mode="lowpass", order=4, cutoff=10, cutoff_high, high_cutoff, zero_phase=True, ripple_db=1, graph)`<br><sub>signal.iir_filter</sub> | 位相のずれない IIR フィルタ。`design`：`butterworth`、`chebyshev1`、`bessel`。`mode`：`lowpass`、`highpass`、`bandpass`、`bandstop`。遮断周波数の単位は 1/(X の単位)（X が秒なら Hz、ms なら kHz）で、サンプリング周波数の 100 万分の 1 以上、半分未満 |
| `app.stft(*, window_size=64, overlap, hop_size, graph)`<br><sub>signal.stft</sub> | 短時間フーリエ変換。指定しなければ、隣り合う窓を 75 % 重ねる |
| `app.envelope(*, graph, curve)`<br><sub>signal.envelope</sub> | 包絡線（上・下）：平均 ± 振幅 |
| `app.wavelet_cwt(*, scales=32, wavelet="morlet", graph)`<br><sub>signal.wavelet_cwt</sub> | 連続ウェーブレット変換。`wavelet`：`morlet`、`ricker` |
| `app.wavelet_denoise(*, levels=4, graph)`<br><sub>signal.wavelet_denoise</sub> | ウェーブレットによるノイズ除去 |
| `app.welch_psd(*, segment_len=128, graph)`<br><sub>signal.welch_psd</sub> | パワースペクトル密度（Welch 法） |
| `app.coherence(table, x_col, y1_col, y2_col, *, graph, curve_a, curve_b, segment_len=128)`<br><sub>signal.coherence</sub> | 2 つの信号の相互相関とコヒーレンス |
| `app.decimate(*, factor=4, graph)`<br><sub>signal.decimate</sub> | 折り返しを防いだ間引き |
| `app.fsd(*, gamma=5, k=1.8, smoothing, graph)`<br><sub>signal.fsd</sub> | フーリエ自己デコンボリューション。`gamma` は取り除く線幅（X の単位、0 より大きい値）、`k` は幅を狭める倍率（1〜4）。以前からの `smoothing` を使うと、`k` は 1/`smoothing`（最大 4）になる |

## 曲線の計算と材料解析

| メソッド | 働き |
|---|---|
| `app.curve_eval(graph_or_op, curve_a, curve_b, *, graph, op)`<br><sub>curvemath.eval</sub> | 2 本の曲線の四則演算（`op` は `add`、`sub`、`mul`、`div`）。X の範囲が重ならないと `ok` が `False` になり、`error` に理由が入る |
| `app.average_curves(graph, *, curves, points, sd_band=True)`<br><sub>curvemath.average_curves</sub> | 平均の曲線と ±SD の帯。曲線が 1 本しかない範囲では、SD は空欄 |
| `app.normalize_curve(*, mode="minmax", ref_x, graph, curve)`<br><sub>curvemath.normalize</sub> | 規格化（`max`、`minmax`、`area`、`zscore`、`ref_x`） |
| `app.integrate_curve(graph, curve, *, plot_curve=False, x_min, x_max, method="linear")`<br><sub>curvemath.integrate</sub> | 面積を求める。`method`：`linear`、`cubic`、`akima` |
| `app.differentiate_curve(*, graph, curve, x_min, x_max)`<br><sub>curvemath.differentiate</sub> | 微分する |
| `app.interpolate_curve(*, method="linear", points=200, x_min, x_max, graph, curve)`<br><sub>curvemath.interpolate</sub> | 等間隔に補間する（`linear`、`spline`、`akima`） |
| `app.subtract_line(*, x1, y1, x2, y2, graph, curve, in_place)`<br><sub>curvemath.subtract_line</sub> | 2 点を通る直線を引く（ベースライン補正） |
| `app.intersections(graph, curve_a, curve_b, *, mark=True)`<br><sub>curvemath.intersections</sub> | 2 本の曲線の交点 |
| `app.lookup_xy(*, x, y, graph, curve)`<br><sub>curvemath.lookup_xy</sub> | X から Y、または Y から X を読む。X が途中で折り返す曲線では、`y` は `None` になり、`y_values` に行きと帰りの値が入る |
| `app.polygon_area(*, graph, curve)`<br><sub>curvemath.polygon_area</sub> | 閉じた曲線（ヒステリシス）の面積 |
| `app.fill_between(graph, curve_a, curve_b, *, color="#1E66B8", alpha=55)`<br><sub>curvemath.fill_between</sub> | 2 本の曲線の間を塗る。塗った範囲はデータに合わせて変わる |
| `app.analyze_tensile(graph, curve, *, table, x_col, y_col, offset=0.002, strain_in_percent, elastic_min, elastic_max, plot_construction=True, add_callout=True, create_true_stress_table=False)`<br><sub>curvemath.offset_yield</sub> | 引張試験の解析：ヤング率、0.2 % 耐力、引張強さ。`offset` はひずみの比率で、% のデータでも同じ。`elastic_min` と `elastic_max` は X 列の単位で書く |
| `app.arrhenius(table, temp_col, rate_col, *, temp_in_celsius=None, use_1000_over_t=True)`<br><sub>curvemath.arrhenius</sub> | アレニウスプロットと活性化エネルギー。`temp_in_celsius=None` は温度列の単位に従う（単位がなければ K） |
| `app.tauc(table, x_col, alpha_col, *, y_col=1, direct=True, x_is_wavelength_nm=True)`<br><sub>curvemath.tauc</sub> | Tauc プロットとバンドギャップ |
| `app.eis_fit(table, freq_col, z_re_col, z_im_col, *, z_real_col, z_imag_col, model="Randles_CPE", z_imag_negated)`<br><sub>curvemath.eis_fit</sub> | 電気化学インピーダンスの等価回路フィット。`model`：`Randles`、`Randles_CPE`。列の値が −Im(Z) なら `z_imag_negated=True` にする |
| `app.analyze_kissinger(table, rate_col, temp_col, *, heating_rates, peak_temps, rate_in_k_per_hour=False, temp_in_celsius=None, top_axis_in_celsius=True, temp_min, temp_max, y_cols, top_axis_celsius=True, plot=True)`<br><sub>curvemath.kissinger</sub> | Kissinger プロットと活性化エネルギー（TDS・DSC）。`temp_in_celsius=None` は温度列の単位に従う（単位がなければ °C） |
| `app.analyze_work_hardening(graph, curve, *, table, smooth_window=11, create_plot=True, plot_mode, x_col, y_col)`<br><sub>curvemath.kocks_mecking</sub> | 加工硬化率、Considère 条件、Hollomon・Voce の係数。`plot_mode`：`considere`、`kocks_mecking` |
| `app.analyze_xrd(graph, curve, *, wavelength=1.540598, xray_energy_kev, instr_fwhm=0.05, scherrer_k=0.9, crystal_system="fcc", c_over_a, strip_kalpha2=False, add_top_d_axis=True, create_wh_plot=True, table, x_col, y_col, radiation)`<br><sub>curvemath.xrd_analyze</sub> | XRD の解析：結晶子径、Williamson-Hall、指数付け、格子定数。`crystal_system`：`fcc`、`bcc`、`sc`、`hcp`、`none` |
| `app.bragg_convert(graph, *, wavelength=1.540598, xray_energy_kev, mode="d_spacing", radiation, values, table, col, out_col, add_top_axis)`<br><sub>curvemath.bragg_convert</sub> | 2θ、d、q の変換。`mode`：`2theta_to_d`、`d_to_2theta`、`2theta_to_q`、`q_to_2theta`、`d_to_q`、`q_to_d` |
| `app.plot_vasp_dos(table, energy_col, dos_cols, *, doscar_path, down_dos_cols, fermi_energy=0.0, vertical_energy=False)`<br><sub>curvemath.vasp_dos</sub> | VASP の状態密度 |
| `app.plot_vasp_bands(table, k_col, band_cols, *, eigenval_path, k_ticks, k_labels, fermi_energy=0.0, e_min=-6.0, e_max=6.0)`<br><sub>curvemath.vasp_bands</sub> | VASP のバンド構造 |
| `app.plot_vasp_band_dos(band_table, dos_table, *, eigenval_path, doscar_path, k_col, band_cols, energy_col, dos_cols, down_dos_cols, k_ticks, k_labels, fermi_energy, e_min=-6, e_max=6)`<br><sub>curvemath.vasp_band_dos</sub> | バンド構造と状態密度を並べた図 |

## 統計

| メソッド | 働き |
|---|---|
| `app.normality(table, col, *, graph)`<br><sub>stats.normality</sub> | 正規性の検定（Shapiro-Wilk、Anderson-Darling、Kolmogorov-Smirnov）。5000 個を超えると Shapiro-Wilk の p 値は近似値なので、`is_normal` は Anderson-Darling の結果で決める |
| `app.outlier(table, col, *, method="grubbs", alpha=0.05, max_outliers=5, mask_outliers)`<br><sub>stats.outlier</sub> | 外れ値の検定（Grubbs、GESD、Dixon Q）`method`：`grubbs`、`gesd`、`dixon` |
| `app.anova_oneway(table, cols, *, posthoc="holm", control, graph, add_brackets)`<br><sub>stats.anova_oneway</sub> | 一元配置分散分析と多重比較。`posthoc`：`holm`、`bonferroni`、`tukey`、`games_howell`、`dunnett` |
| `app.anova_twoway(table, factor_a, factor_b, response, *, factor_a_col, factor_b_col, response_col, plot=True)`<br><sub>stats.anova_twoway</sub> | 二元配置分散分析。データのない組み合わせがあると、主効果は Type II の平方和で計算する。交互作用を検定できないときは `p_interaction` が `None` になる |
| `app.nonparametric(table, cols, *, test, graph, add_brackets)`<br><sub>stats.nonparametric</sub> | ノンパラメトリック検定。`test` を省くと（`auto`）、先に正規性を調べ、正規分布とみなせるデータにはパラメトリック検定（Welch の t 検定、3 群以上なら分散分析と Tukey）を使う。使った検定は結果の `test` に入る。`test`：`auto`、`mann_whitney`、`wilcoxon`、`kruskal_wallis`、`friedman` |
| `app.paired_plot(table, col_a, col_b, *, before_col, after_col, wilcoxon)`<br><sub>stats.paired_plot</sub> | 対応のある 2 群の前後比較図。対になった点を線で結び、平均と標準誤差、対応のある検定の p 値を付ける |
| `app.bland_altman(table, col_a, col_b)`<br><sub>stats.bland_altman</sub> | Bland-Altman 図 |
| `app.passing_bablok(table, x_col, y_col, *, lambda=1, plot=True)`<br><sub>stats.passing_bablok</sub> | Passing-Bablok・Deming 回帰。10,000 行まで。Deming 回帰の `lambda` は、x の誤差分散を y の誤差分散で割った値 |
| `app.weibull(table, col, *, censor_col, three_param, mle, plot, censor_coding)`<br><sub>stats.weibull</sub> | ワイブル解析（打ち切り、3 母数も可）。破壊か打ち切りかの欄が空の行と、読めない語の行は除く。`censor_coding`：`0`（1 = 破壊、0 = 打ち切り。省略時）、`1`（0 = 破壊、1 = 打ち切り）。[例](../docs/features-and-analysis.ja.md#破壊と打ち切り) |
| `app.probability_plot(table, col, *, distribution="lognormal", position, return_period, plot)`<br><sub>stats.probability_plot</sub> | 対数正規・グンベルの確率プロット（最大欠陥寸法など）`distribution`：`lognormal`、`gumbel`。`position`：`median`、`mean`、`hazen`、`blom` |
| `app.kaplan_meier(table, time_col, event_col, *, group_col)`<br><sub>stats.kaplan_meier</sub> | Kaplan-Meier 生存曲線とログランク検定。`event_col` は 1（発生）と 0（打ち切り）か、`failed`、`censored` などの[語](../docs/features-and-analysis.ja.md#破壊と打ち切り) |
| `app.roc(table, state_col, score_cols, *, score_col, plot=True)`<br><sub>stats.roc</sub> | ROC 曲線と AUC |
| `app.pca(table, cols, *, standardize=True, biplot=True)`<br><sub>stats.pca</sub> | 主成分分析 |
| `app.correlation(table, cols, *, method="pearson", plot_heatmap=True)`<br><sub>stats.correlation</sub> | 相関行列（Pearson、Spearman）`method`：`pearson`、`spearman` |
| `app.clustering(table, cols, *, k=3, method="kmeans", linkage="ward", plot=True)`<br><sub>stats.clustering</sub> | クラスタリング（k-means、階層型）`method`：`kmeans`、`hierarchical`。`linkage`：`ward`、`complete`、`average` |
| `app.confidence_ellipse(graph, *, curve, level=0.95, prediction)`<br><sub>stats.confidence_ellipse</sub> | 散布図に信頼楕円・予測楕円を描く |

## ガジェットと画像の読み取り

| メソッド | 働き |
|---|---|
| `app.attach_gadget(graph, gadget_type, *, type, curve, x_min, x_max, y_min, y_max)`<br><sub>gadget.attach</sub> | 範囲を選んで値を読むガジェットを付ける。省いた限界は、データの端になる |
| `app.set_gadget_roi(graph, *, x_min, x_max, y_min, y_max, x1, x2)`<br><sub>gadget.set_roi</sub> | ガジェットの範囲やカーソルを動かす。省いた値は変わらない |
| `app.query_gadget(graph, *, create_table)`<br><sub>gadget.query</sub> | ガジェットの値を読む |
| `app.clear_gadgets(graph)`<br><sub>gadget.clear</sub> | ガジェットを外す |
| `app.digitize(path, *, image_path, cal_points, color="#DC1E1E", tolerance=50, samples=100, mode, plot, table_name)`<br><sub>digitizer.extract</sub> | 画像のグラフから数値を読み取る |

## GUI の検査と操作

| メソッド | 働き |
|---|---|
| `app.gui_record_start(path, *, record_hover=False, move_interval_ms=15)`<br><sub>gui.record_start</sub> | マウスとキーの操作の記録を始める（パスワード欄は記録しない） |
| `app.gui_record_stop(path, *, include_recording=True)`<br><sub>gui.record_stop</sub> | 記録を終え、内容を返す・保存する |
| `app.gui_record_status()`<br><sub>gui.record_status</sub> | 記録中・再生中かを調べる |
| `app.gui_replay(recording, *, path, speed=1.0, max_gap_ms=2000, settle_ms=100, timeout_ms=120000, coords="auto", shortcuts=True, screenshot, screenshot_target="main", check=True)`<br><sub>gui.replay</sub> | 記録した操作を再生する。`coords`：`auto`、`pixel`、`relative` |
| `app.gui_tree(*, target, window, visible_only=True, max_depth=8, max_nodes=400, text_contains, name_contains, class_name)`<br><sub>gui.tree</sub> | 画面部品の一覧（名前、文字、位置） |
| `app.gui_click(*, target, object_name, text, window, button="left", double_click=False, mods, x, y, settle_ms=80, timeout_ms=10000)`<br><sub>gui.click</sub> | 部品をクリックする。`button`：`left`、`right`、`middle` |
| `app.gui_key(*, key, shortcut, text, mods, target, object_name, window, settle_ms=50, timeout_ms=10000)`<br><sub>gui.key</sub> | キーや文字を入力する |
| `app.gui_screenshot(path, *, target="main", widget_target)`<br><sub>gui.screenshot</sub> | 画面を PNG に保存する |
| `app.gui_layout_lint(graph, *, auto_adjust=False)`<br><sub>gui.layout_lint</sub> | グラフの文字の切れ、重なり、はみ出しを調べる |
| `app.gui_ui_lint(window, *, check_mnemonics=True)`<br><sub>gui.ui_lint</sub> | 画面部品の文字切れなどを調べる |

## 対応する RPC がないメソッド

| メソッド | 働き |
|---|---|
| `app.graph(name)` | 名前からグラフを取り出す |
| `app.table(name)` | 名前から表を取り出す |
| `app.matrix(name)` | 名前から行列を取り出す |
| `app.workbook(name)` | 名前からブックを取り出す |
| `app.plot_bars(...)` | 棒グラフ（`plot_xy` の棒グラフ版） |
| `app.plot_heatmap(...)` | 行列や 2 次元配列のヒートマップ |
| `app.to_pptx(path, graphs, ...)` | `.pptx` を作る・更新する（[引数](../docs/cheatsheet.ja.md#7-powerpoint)） |
| `g.to_pptx(path, ...)` | そのグラフだけを `.pptx` にする |
| `g.isij_style()` / `g.lab_slide_style()` / `g.slide_style()` | プリセット `isij_85mm` / `lab_slide_83mm` / `slide_28pt` を当てる |
| `g.diagnose_layout()` | 配置の警告だけを返す |
| `tbl.to_dataframe()` / `tbl.to_numpy()` / `tbl.get_data_dict()` | 表を pandas・NumPy・辞書で受け取る |
| `m.to_numpy()` | 行列を NumPy で受け取る |
| `m.plot_heatmap()` / `m.plot_contour()` / `m.plot_grayscale()` / `m.plot_3d()` | 行列を作図する |
| `app.call(method, **params)` | RPC を名前で直接呼ぶ |
| `app.reconnect()` / `app.close()` | 接続し直す / 終える |

## 補足

### 戻り値

- 作図のメソッドはグラフ `g` を返します。`plot_vasp_dos`、`plot_vasp_bands`、`plot_vasp_band_dos` は結果の辞書を返します。
- フィットと解析のメソッドは結果の辞書を返します。中身は `print(r)` で確かめられます。
- フィットのパラメータがデータから決まらないときは、`r["converged"]` が `False`、そのパラメータの誤差が `None` になり、`r["convergence_message"]` に名前が入ります。
- 点の数がパラメータの数より少ないと、`tg.RpcError` になるか、`ok=False` が返ります。
- `ok` が `False` のときは、`error`、または `message`、`notice`、`convergence_message` などに理由が入ります。
- `fit_linear`、`fit_polynomial`、`fit_nonlinear`、`weibull` は、除いた点があると `r["notes"]` で知らせます。`analyze_xrd` の `notes` には、結晶子径や格子ひずみが `None` になった理由が入ります。`analyze_kissinger` では、活性化エネルギーが正にならないことを知らせます。
- 統計量が `None` のときは、`notice` に理由が入ります。`anova_oneway`、`anova_twoway`、`nonparametric` では、群内の値にばらつきがなく、統計量が無限大です。`normality` では、値がすべて等しく、検定できません。`kaplan_meier` では、群が 1 つだけで、比べる相手がありません。

### どの曲線が使われるか

- `graph` を省くと作業中のグラフ、`curve` を省くとその最初の曲線が使われます。曲線は番号（0 から）か名前で指定します。
- `graph` の代わりに `table` を渡すと、`curve` はその表の Y 列を指します。列の名前か、何番目の Y 列か（0 から）で指定し、省くと最初の Y 列が使われます。
- 複数の曲線をまとめて扱うメソッド（`fit_global`、`compare_datasets`、`batch_peaks`、`average_curves`）は、フィット曲線と数式の曲線を除きます。含めたいときは `curves` で指定してください。
- 2 本の曲線を使うメソッド（`curve_eval`、`coherence`、`intersections`、`fill_between`）は、省くと最初の 2 本を使います。片方だけ指定したときは、その 2 本のうちもう一方が相手になります。
- Y の列が同じで X の列が違う曲線が 2 本あると、どちらか決められないため、解析のメソッドはエラーになります。調べたい曲線だけを別のグラフに描いてください。

### 描かれる列

`plot_box`、`plot_violin`、`plot_histogram` で `cols` を省くと、次の列を描きます。

- 呼び出しに直接渡したデータ（辞書、DataFrame など）では、すべての列を描きます。
- すでにある表では、X の列を除き、そのことを `UserWarning` で知らせます。X の列も描くときは、`cols` で指定してください。

### 軸の範囲

`xlim=(0, 10)` と `ylim=(0, 500)` は、`plot_stacked_bars`、`plot_double_y`（`ylim` は左軸）、`plot_waterfall`、`plot_histogram`、`plot_box`、`plot_violin`、`plot_pareto`、`plot_qq`、`plot_vectors`、`plot_function`、`plot_matrix` でも使えます。ほかのグラフでは `g.set_axis("x", lim=(0, 10))` を使ってください。

### 表に入れられる値

- 数値、文字、日時、`None` です。`True` と `False` は 1 と 0 になります。ほかの型は `TypeError` になります。時間の長さは `values / np.timedelta64(1, "s")` のように数値に直してください。
- 日付は文字として入り、文字の列を X にすると、点は等間隔に並びます。時間の軸にするには、作図の前に `tbl.set_meta("Date", mode="datetime")` と指定してください。
- 日時の列に新しい値を入れると、日時として読み、列の型は日時のままです。読めない値は空のセルになり、`UserWarning` で知らせます。
- 日時を表す数値は 2 種類あります。列の式と型の変換では、1970-01-01 00:00 からの日数です。日時の軸では UTC のユリウス日で、`set_axis(min=...)`、基準線、`major_ticks`、フィットや曲線演算の結果シートが当てはまります。換算は `軸の値 = 日数 + 2440587.5 - 時差(時間) / 24` です。日本時間では `日数 + 2440587.125` となり、0 時の端数は .125 です。夏時間のある地域では、一年を通して標準時の時差を使います。
- 式のある列に値を書き込むと、書き込んだ行の式は外れます。
- DataFrame に `A` という列が 2 つあると、2 つ目は `A 1` になります。

### エラー

| 例外 | 起きるとき |
|---|---|
| `tg.RpcError` | 引数や名前の間違い、計算できないデータ。列名などを間違えたときは `err.available` に候補が入ります。ダイアログやメニューが出ていて、窓を閉じたり元に戻したりできないときも |
| `TypeError`、`ValueError` | 表に入れられない型の値、`.pptx` で終わらない `to_pptx` の保存先 |
| `tg.ToriGraphTimeoutError` | 応答が時間内に返らない（既定は 120 秒） |
| `tg.ToriGraphDisconnectedError` | ToriGraph が終了した、接続が切れた |
| `tg.BatchReadError` | `with app.batch():` の中で値を読もうとした |

次のときは `UserWarning` が出ます。呼び出しはそのまま実行されます。

| 警告 | 出るとき |
|---|---|
| `'...' was ignored` | 打ち間違いなどで、ToriGraph の知らない引数を渡した。`app.call` では、結果の `param_warnings` にも入ります |
| `Not plotted: X column ...` | `cols` を省いた（[描かれる列](#描かれる列)） |
| 日付が文字として入っている | `plot_xy`、`add_curve`、`plot_double_y`、`plot_waterfall` の X がそのような日付だった |
| データが足りない | `plot_3d_matrix`、`plot_3d_xyz` で何も描けない |

### `g.inspect()` の警告

| 警告 | 意味 |
|---|---|
| `EMPTY_CURVE` | データのない曲線がある |
| `CURVE_CLIPPED_BY_AXIS` | 曲線が軸の範囲からはみ出している |
| `NONPOSITIVE_DATA_ON_LOG_AXIS` | 対数軸に 0 以下の値がある |
| `TICK_LABEL_COLLISION` | 目盛りのラベルが重なっている、または場所が足りずに一部が描かれていない |
| `AXIS_TITLE_CLIPPED` | 軸の題が軸より長い、またはページからはみ出している |
| `LEGEND_OVERLAPS_DATA`、`CALLOUT_OVERLAPS_DATA`、`CALLOUT_OVERLAPS_LEGEND` | 凡例や文字が重なっている |
| `CALLOUT_CLIPPED_BY_CANVAS` | 文字がはみ出している |
| `DISABLED_AXIS_HAS_TITLE_OR_CURVE` | 非表示の軸に題や曲線がある |
| `PANEL_CANVAS_SIZE_MISMATCH` | 複数のパネルで枠の大きさが違う |

多くは `g.auto_layout()` で直ります。

### `to_python_script()` で再現されないもの

`g.to_python_script("redraw.py")` は、グラフを描き直すコードを作ります。再現できない要素は、コードの先頭に `# 未再現: ...` と書かれます。

- 積み上げ棒、曲線のずらし（ウォーターフォール）
- ベクトル図、確率目盛り、独自の目盛りラベル
- データラベル、貼り付けた画像、手で動かした題・軸・パネルの位置、太字や斜体の文字（`g.add_text` で加えた文字の太字は再現します）
- 塗りの模様、片側だけのエラーバー、線と違う色のシンボル
- 3D グラフの色と軸範囲
- フィットや解析の計算（描かれた線は、数値データとして描き直します）

## 古い名前

次の古い名前も動きますが、使うと `DeprecationWarning` が出ます。

| 今の名前 | 古い名前 |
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

# ToriGraph CLI・JSON-RPC 2.0・Python 自動化リファレンス (v1.1.0)

[English](cli-and-automation.md) | **日本語**

[ドキュメント一覧](README.md) · [機能・解析](features-and-analysis.ja.md) · [アーキテクチャ](architecture.md) · [Python SDK (JA)](../python/README.md) · [Python SDK (EN)](../python/README.en.md)

本リファレンスは **ToriGraph 1.1.0（`GUI 1.0.0`）** のコマンドラインオプション（`scidavis/src/main.cpp`）、環境変数、JSON-RPC 2.0 通信と認証モデル（`libscidavis/src/PythonAutomationServer.cpp`）、および 13 ドメインの Python SDK API カタログ（`python/torigraph/client.py`）をまとめています。

---

## 1. コマンドラインインターフェース（`ToriGraph.exe`）

```text
ToriGraph [options] [file_name]
```

### CLI オプション一覧

| フラグ | 引数 | 動作 |
| :--- | :--- | :--- |
| `-v`, `--version` | — | ToriGraph のバージョン（`ToriGraph 1.1.0`）・リリース日（`2026-12-25`）・著作権表示を stdout に出力して終了コード `0` で終了（`--run-python` 以降はスクリプトへ渡されます）。 |
| `-h`, `--help` | — | CLI オプション一覧を表示して終了コード `0` で終了（`--headless` または Unix では stdout、Windows GUI 起動時はダイアログ表示）。 |
| `-a`, `--about` | — | バージョン情報ダイアログを表示して終了コード `0` で終了（`--headless` なしの単独指定時）。 |
| `-l=XX`, `--lang=XX` | `XX` (`en`, `ja`, ...) | 指定した UI 言語（`en` または `ja`）で起動します。 |
| `--ui-style` | `gui_1_0_0` \| `torigraph` | **`GUI 1.0.0`**（既定のクラシックメニュー＋四辺ツールバー UI）または **ToriGraph リボン UI**（`torigraph`）で起動します。`--ui-style <値>` と `--ui-style=<値>` の両形式に対応しています。 |
| `-m`, `--manual` | — | クイックガイド（`F1` と同じページ）を既定のブラウザで開いて終了コード `0` で終了（`--headless` なしの単独指定時）。 |
| `-x`, `--execute` | `<script>` | `[file_name]` に指定したスクリプトファイルを実行します。 |
| `--headless` | — | Python 自動化向けに GUI ウィンドウを表示せず起動します。設定の保存やクラッシュ復旧ダイアログを無効化し、Windows ではクリップボード専用 OLE を初期化してローカル JSON-RPC 2.0 サーバーを起動します。 |
| `--rpc-port` | `<port>` (`0–65535`) | ループバック（`127.0.0.1`）の JSON-RPC 2.0 TCP サーバーを指定ポートへバインドします（`0` は OS 自動割り当て）。`--rpc-port <port>` / `--rpc-port=<port>` 両対応。 |
| `--rpc-port-file` | `<path>` | バインドされた JSON-RPC エンドポイント URL（`pipe://...` または `tcp://127.0.0.1:...`）を `QSaveFile` で `<path>` へアトミックに書き込みます。 |
| `--rpc-pipe` | `<name>` | ユーザー専用のローカル名前付きパイプ（`QLocalServer`）で JSON-RPC 2.0 サーバーを起動します（`--headless` で省略時は `torigraph_rpc_<PID>`）。 |
| `--run-python` | `<script.py> [args...]` | RPC サーバーを起動（未起動時）し、`TORIGRAPH_RPC_ENDPOINT`、`TORIGRAPH_RPC_TOKEN`（TCP 時）、`PYTHONPATH` を自動設定して `<script.py>` を実行します。`<script.py>` 以降の引数はすべて Python スクリプトへ渡されます。 |
| `-Embedding`, `/Embedding` | — | PowerPoint / Word から埋め込みグラフを再編集する際に起動される Windows COM/OLE Out-of-Process サーバーモード（`ToriGraph.Graph.1`）。 |
| `--` | — | ToriGraph 側のオプション解析を終了し、残りを `[file_name]` またはスクリプト引数として渡します。 |
| `[file_name]` | `<path>` | 起動時に開くファイル：`.sciprj`, `.sciprj.gz`, `.qti`, `.qti.gz`, `.opj`, `.opju`, `.ogm`, `.ogw`, `.ogg`, `.org`, `.xlsx`, `.xlsm`, `.py`, または ASCII データファイル。 |

### 終了コード

| コード | 意味 |
| :--- | :--- |
| `0` | 正常終了（`--version`、`--help`、`--about`、`--manual`、通常終了、または `--headless --run-python` スクリプトが `0` で終了）。 |
| `2` | CLI 引数検証または RPC 起動エラー（不正な `--rpc-port`、引数値の欠落、`--rpc-pipe` / TCP ポートのバインド失敗、`--rpc-port-file` 書き込み失敗）。 |
| `<script rc>` / `1` | `--headless --run-python` 実行時、Python 子プロセスの終了コードをそのまま返します（異常終了や起動失敗時は `1`）。 |

---

## 2. 環境変数

| 変数名 | 用途 |
| :--- | :--- |
| `TORIGRAPH_RPC_ENDPOINT` | 接続先 RPC エンドポイント URI（`pipe://<name>` または `tcp://127.0.0.1:<port>`）。`torigraph.connect()` が参照し、`--run-python` や内蔵コンソールから自動注入されます。 |
| `TORIGRAPH_RPC_TOKEN` | ループバック TCP 接続の `rpc.auth` 認証に使う 256-bit 16 進ベアラー・トークン。TCP 待機時に `--run-python` が自動注入します。 |
| `TORIGRAPH_EXE` | `torigraph.launch()` / `torigraph.connect()` がヘッドレス版を起動するときに使う `ToriGraph.exe` の明示パス（Windows インストーラーが自動設定）。 |
| `TORIGRAPH_UI_STYLE` | 保存済み設定を変更せずに初期 UI スタイル（`gui_1_0_0` = **`GUI 1.0.0`**、または `torigraph` = リボン UI）を上書き指定します。 |
| `TORIGRAPH_NO_OLE_REGISTER` | 非ゼロを設定すると起動時の HKCU COM/OLE レジストリ自動書き込み（`SciDAVisOle::ensureRegistrationAtStartup()`）を抑止します。`scripts/dev.ps1` とテストランナーでは自動設定されます。 |
| `TORIGRAPH_NO_JA_UI_FONT` | 設定すると BIZ UDPGothic が入っていても「無い PC」と同じ動き（UI・グラフとも Arial＋Windows の代替フォント）になります。検証用です（[トラブルシューティング](troubleshooting.ja.md) の第 4 節）。 |
| `QT_OPENGL` | ハードウェア OpenGL ドライバがない環境・RDP・CI で `software` を指定するとソフトウェア描画へ安全にフォールバックします。 |
| `QT_FONT_DPI` | Qt の論理 DPI を固定します（`scripts/dev.ps1` と視覚回帰テストでは `96` を指定して表示を一定に保ちます）。 |
| `TORIGRAPH_NTFY_TOPIC` | `scripts/notify-phone.ps1`（`dev.ps1 ... -Notify`）がビルド・テスト完了通知に使う ntfy トピック名。 |
| `TORIGRAPH_PYTHON_EXECUTABLE` | `--run-python` および内蔵 Python コンソールで使用する Python 実行ファイルのパス上書き。 |
| `TORIGRAPH_SETTINGS_INI` | ユーザーレジストリ／プロファイルから `QSettings` を分離するための INI ファイルパス（自動テストで使用）。 |

---

## 3. JSON-RPC 2.0 トランスポートとセキュリティモデル

ToriGraph は **改行区切り UTF-8 JSON-RPC 2.0** フレーム（最大フレーム長 64 MiB）で通信します。

### 通常 GUI 起動時に無制限の RPC ポートを開かない理由
`--headless`、`--rpc-port`、`--rpc-port-file`、`--rpc-pipe`、`--run-python` を付けずに通常起動した場合、`main.cpp` は `PythonAutomationServer::stop()` を維持します。自動化セッションまたは Python 自動化コンソールを明示的に開かない限り、TCP ソケットも名前付きパイプも開かれません。

### ローカル名前付きパイプ（`pipe://<name>`）— 推奨既定方式
- **`--headless`・`--run-python`・Python コンソールの既定:** まず `startLocalPipe()` を試行し、利用不可の場合のみループバック TCP（`127.0.0.1:0`）へフォールバックします。
- **OS レベルのアクセス制御:** `QLocalServer::UserAccessOption` により接続元を現在のログイン OS ユーザーのみに制限します（Windows: `\\.\pipe\<name>`、Linux/macOS: `$TMPDIR/<name>` または `/tmp/<name>`）。OS ACL によるユーザー隔離が効くため、名前付きパイプ接続では追加のトークンハンドシェイクは不要です。

### ループバック TCP（`tcp://127.0.0.1:<port>`）とトークン認証
- **ループバック専用バインド:** TCP リスナーは必ず `127.0.0.1` のみにバインドされます。
- **必須 `rpc.auth` ハンドシェイク:** 新規 TCP 接続の最初のリクエストは `{"jsonrpc":"2.0","id":0,"method":"rpc.auth","params":{"token":"..."}}` でなければなりません。256-bit ランダムトークンを定時間比較し、未認証呼び出しには `-32001`（`Unauthorized: rpc.auth required`）を返して切断します。
- **ユーザー専用トークンファイル:** TCP 起動時、Windows では所有者専用 ACL 付きで `%LOCALAPPDATA%\ToriGraph\rpc\tcp_<port>.token` に書き出され、終了時に削除されます。
- **クライアント側のトークン解決優先順:** （1）`tg.connect(token=...)` 引数 →（2）URI クエリ `?token=...` →（3）`TORIGRAPH_RPC_TOKEN` 環境変数 →（4）ローカル `tcp_<port>.token`（ループバック時のみ）。

### アプリ内 Python 自動化コンソール
**「ツール」→「Python 自動化コンソール」**（`GUI 1.0.0` では `Ctrl+Alt+Y`）を開くとオンデマンドでローカル RPC サーバーが起動し、`TORIGRAPH_RPC_ENDPOINT`、`TORIGRAPH_RPC_TOKEN`、`PYTHONUTF8=1`、および同梱 `python/` への `PYTHONPATH` を設定してスクリプトを実行します。site-packages への事前インストールなしに `import torigraph as tg` が利用できます。

---

## 4. API マップ（13 ドメイン / 248 カタログ化メソッド）

`libscidavis/src/PythonAutomationServer.cpp` の `kApiCatalogSpecs[]` に登録されている全メソッド（`ping` + 247 個のドメインメソッド = **合計 248 メソッド**）：

| ドメイン | 件数 | 主な範囲と代表メソッド |
| :--- | :---: | :--- |
| `app` | 34 | `ping` + 33 個の `app.*`：ライフサイクル（`app.info`, `app.new_project`, `app.open_project`, `app.save_project`）、API 自己探索（`app.supported_methods`, `app.describe_api`）、バッチ（`app.batch`）、読込（`app.import_csv`, `app.import_opj`, `app.import_xlsx`）、サンプル（`app.list_sample_datasets`, `app.load_sample_dataset`）、ウィンドウ管理（`app.list_windows`, `app.window_info`, `app.activate_window`, `app.rename_window`, `app.close_window`, `app.clone_window`）、言語（`app.set_language`, `app.get_language`）、再計算（`app.set_recalc_mode`, `app.recalculate`）、Undo/Redo、UI 制御（`app.set_focus_hud`, `app.get_focus_hud`, `app.set_workspace_mode`, `app.get_ui_style`, `app.set_ui_style`, `app.check_updates`, `app.list_actions`, `app.trigger_action`, `app.grab_gui_diagnostic`）。 |
| `workbook` | 11 | 複数シートブック：`workbook.create`, `workbook.list`, `workbook.add_sheet`, `workbook.attach_sheet`, `workbook.detach_sheet`, `workbook.set_current`, `workbook.move_sheet`, `workbook.rename_sheet`, `workbook.rename`, `workbook.delete_sheet`, `workbook.ungroup`。 |
| `table` | 25 | ワークシート CRUD・変換：`table.create`, `table.get_info`, `table.resize`, `table.add_column`, `table.remove_column`, `table.set_column_data`, `table.get_column_data`, `table.set_data_dict`, `table.paste_tsv`, `table.set_cell`, `table.get_cell`, `table.set_column_meta`, `table.set_col_metadata`, `table.get_column_meta`, `table.set_formula`, `table.recalculate`, `table.mask_rows`, `table.unmask_rows`, `table.clear_masks`, `table.get_masked_rows`, `table.sort`, `table.column_stats`, `table.row_stats`, `table.export_csv`, `table.to_matrix`。 |
| `matrix` | 14 | 2D 数値行列：`matrix.create`, `matrix.get_info`, `matrix.set_coordinates`, `matrix.set_data`, `matrix.get_data`, `matrix.set_formula`, `matrix.transpose`, `matrix.invert`, `matrix.determinant`, `matrix.flip`, `matrix.fft2d`, `matrix.filter2d`, `matrix.analyze_2d_peaks`, `matrix.to_table`。 |
| `plot` | 25 | 作図：`plot.xy`, `plot.stacked_bars`, `plot.add_curve`, `plot.remove_curve`, `plot.add_error_bars`, `plot.double_y`, `plot.waterfall`, `plot.histogram`, `plot.histogram_cumulative`, `plot.box`, `plot.violin`, `plot.pareto`, `plot.qq`, `plot.pie`, `plot.vectors`, `plot.ternary`, `plot.polar`, `plot.color_scatter`, `plot.density2d`, `plot.pole_figure`, `plot.function`, `plot.matrix`, `plot.3d_matrix`, `plot.3d_xyz`, `plot.3d_function`。 |
| `graph` | 56 | ページ/レイヤー/軸/体裁/検査/出力：`graph.get_info`, `graph.inspect`, `graph.auto_layout`, `graph.fix_layout`, `graph.to_python`, `graph.add_layer`, `graph.remove_layer`, `graph.add_linked_layer`, `graph.add_inset_layer`, `graph.add_inset`, `graph.arrange_layers`, `graph.merge_graphs`, `graph.set_page_size`, `graph.fit_page_to_layers`, `graph.fit_layers_to_page`, `graph.apply_style_preset`, `graph.apply_frame_preset`, `graph.set_aspect_ratio`, `graph.copy_format`, `graph.paste_format`, `graph.batch_clone`, `graph.set_title`, `graph.set_axis`, `graph.set_category_labels`, `graph.sync_axis_color`, `graph.set_axis_break`, `graph.step_zoom_history`, `graph.add_reference_line`, `graph.remove_reference_line`, `graph.clear_reference_lines`, `graph.add_shaded_band`, `graph.add_error_band`, `graph.rebuild_density2d`, `graph.set_grid`, `graph.set_curve_style`, `graph.set_curve_visible`, `graph.move_curve`, `graph.set_stack_offsets`, `graph.apply_series_scheme`, `graph.apply_palette`, `graph.set_colorbar`, `graph.set_legend`, `graph.auto_place_legend`, `graph.set_panel_labels`, `graph.apply_square_frame`, `graph.drop_columns`, `graph.add_text`, `graph.add_arrow`, `graph.remove_marker`, `graph.mask_region`, `graph.clear_masks`, `graph.export`, `graph.copy_image`, `graph.copy_ole`, `graph.export_ole`, `graph.set_3d_options`。 |
| `gui` | 10 | GUI 検査・記録・再生・静的レイアウト検査：`gui.record_start`, `gui.record_stop`, `gui.record_status`, `gui.replay`, `gui.tree`, `gui.click`, `gui.key`, `gui.screenshot`, `gui.layout_lint`, `gui.ui_lint`。 |
| `analysis` | 17 | フィッティングとピーク分離：`analysis.list_fit_models`, `analysis.fit_linear`, `analysis.fit_york`, `analysis.fit_polynomial`, `analysis.fit_nonlinear`, `analysis.fit_global`, `analysis.fit_piecewise`, `analysis.fit_robust`, `analysis.fit_quantile`, `analysis.fit_logistic`, `analysis.fit_mlr`, `analysis.fit_implicit_odr`, `analysis.fit_surface_3d`, `analysis.compare_models`, `analysis.compare_datasets`, `analysis.analyze_peaks`, `analysis.batch_peaks`。 |
| `gadget` | 4 | ROI・カーソルガジェット：`gadget.attach`, `gadget.set_roi`, `gadget.query`, `gadget.clear`。 |
| `signal` | 13 | 信号処理・フィルタ：`signal.smooth`, `signal.savgol_derivative`, `signal.fft`, `signal.fft_filter`, `signal.iir_filter`, `signal.stft`, `signal.envelope`, `signal.wavelet_cwt`, `signal.wavelet_denoise`, `signal.welch_psd`, `signal.coherence`, `signal.decimate`, `signal.fsd`。 |
| `curvemath` | 22 | 曲線演算・材料科学：`curvemath.eval`, `curvemath.average_curves`, `curvemath.normalize`, `curvemath.integrate`, `curvemath.differentiate`, `curvemath.interpolate`, `curvemath.subtract_line`, `curvemath.intersections`, `curvemath.lookup_xy`, `curvemath.polygon_area`, `curvemath.fill_between`, `curvemath.offset_yield`, `curvemath.arrhenius`, `curvemath.tauc`, `curvemath.eis_fit`, `curvemath.kissinger`, `curvemath.kocks_mecking`, `curvemath.xrd_analyze`, `curvemath.bragg_convert`, `curvemath.vasp_dos`, `curvemath.vasp_bands`, `curvemath.vasp_band_dos`。 |
| `stats` | 16 | 統計・信頼性・多変量：`stats.normality`, `stats.outlier`, `stats.anova_oneway`, `stats.anova_twoway`, `stats.nonparametric`, `stats.paired_plot`, `stats.bland_altman`, `stats.passing_bablok`, `stats.weibull`, `stats.probability_plot`, `stats.kaplan_meier`, `stats.roc`, `stats.pca`, `stats.correlation`, `stats.clustering`, `stats.confidence_ellipse`。 |
| `digitizer` | 1 | 画像からの数値抽出：`digitizer.extract`。 |

---

## 5. 主な自動化ワークフロー

### API 自己探索（`app.describe_api`）と UI スタイル切替（`app.set_ui_style`）
実行中のサーバーからパラメータスキーマ・型・選択肢・既定値・SDK 例を直接照会できます。また **`GUI 1.0.0`**（`gui_1_0_0`）とリボン UI（`torigraph`）の切り替えも可能です（`persist=False` で保存済み設定を変更せずプレビュー切替）：
```python
import torigraph as tg

with tg.connect() as app:
    graph_api = app.describe_api(domain="graph")
    fit_schema = app.describe_api("analysis.fit_nonlinear")
    app.set_ui_style("gui_1_0_0", persist=False)
```

### アトミックな単一往復パイプライン（`app.batch`）
`app.batch(atomic=True, stop_on_error=True, defer_replot=True)` を使うと、複数コマンドを 1 回の RPC 往復で実行できます（`$prev.<key>` や `$steps[i].<key>` の結果参照、再描画の集約、失敗時の自動ロールバックに対応）。
```python
with app.batch(atomic=True, defer_replot=True) as b:
    tbl = app.create_table(rows=3, cols=2, name="Tensile")
    tbl.set_data_dict({"Strain": [0.0, 0.1, 0.2], "Stress": [0.0, 210.0, 415.0]})
    g = app.plot_xy(tbl, "Strain", ["Stress"], style="line")
    g.apply_style_preset("lab_slide_83mm")
```
*(※ `get_*`・`list_*`・`describe_api`・`to_python_script` などの参照専用メソッドは遅延 `with app.batch():` ブロック内では記録できません。)*

### レイアウト検査と自動修復（`g.inspect()`, `g.auto_layout()`）
`g.inspect(include_ticks=True, diagnose=True)` はレイヤー・キャンバス・凡例・注釈・目盛りの境界矩形とともに確定的な診断警告を返します：
- `DISABLED_AXIS_HAS_TITLE_OR_CURVE` / `TICK_LABEL_COLLISION` / `EMPTY_CURVE`
- `CURVE_CLIPPED_BY_AXIS` / `NONPOSITIVE_DATA_ON_LOG_AXIS`
- `LEGEND_OVERLAPS_DATA` / `CALLOUT_CLIPPED_BY_CANVAS` / `CALLOUT_OVERLAPS_LEGEND` / `CALLOUT_OVERLAPS_DATA`
- `PANEL_CANVAS_SIZE_MISMATCH`

`g.auto_layout()` は 5 段階の自動配置ソルバ（余白調整、ページ寸法調整、目盛り角度調整、凡例の外側配置等）で重なりや見切れを自動解消します。

### 再現用 Python スクリプト生成（`g.to_python_script()`）
`g.to_python_script(path=None, embed_data="inline", standalone=True)`（RPC `graph.to_python`）は、グラフのデータ（`inline` / `csv` / `reference`）・スタイル・軸・レイヤー・インセット・基準線・注釈を完全に再現する実行可能な Python スクリプトを生成します。

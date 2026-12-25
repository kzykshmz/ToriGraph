# Changelog — ToriGraph

All notable changes to **ToriGraph** (a derivative of SciDAVis) are documented below.
The historical upstream SciDAVis changelog is preserved at the bottom of this file.

---

## v1.1.0 (2026-12-25)

### English

#### Direct Graph Editing, `GUI 1.0.0` Inspector & Side-by-Side Workspace
- **1-click direct graph editing (`#2563EB` hover highlight & pointing-hand cursor)**: Click directly on graph elements to edit them in place via compact floating cards with Undo/Redo support:
  - **4 plot frame borders** (`Bottom` / `Left` / `Top` / `Right`): adjust From/To scale, major step, line width, inward ticks, and `Log10` scale directly from the frame edge.
  - **Tick numbers**: customize font family, font size (with optional 4-axis sync), Bold/Italic, and color.
  - **Axis and plot titles, per-curve legend rows, and text annotations**: edit title/label text alongside line/symbol style on legend rows, and rich-text annotations (`x₂`, `x²`, Greek `αβγ`) with font, size, Bold/Italic, and color controls.
- **Auto-expanding Object Manager + Live Property Inspector**: In `GUI 1.0.0`, the combined Object Manager and live Property Inspector dock opens expanded by default at a `290 px` width for immediate curve, axis, and object adjustments without extra modal dialogs.
- **Non-overlapping `Table | Graph` side-by-side tiling (`Suite 70c`)**: Automatically tiles the source table and newly created graph side by side (~38% table / ~62% graph) with no overlap, and can be triggered anytime via **Window → Arrange Side by Side** or the Standard toolbar split-view button (`split-view` duotone icon).

#### Rendering, Focus Safety, CI & Quality Assurance
- **Non-wrapping long Japanese axis titles (`Suite 220`)**: Disabled automatic `Qt::TextWordWrap` on axis titles so long CJK titles on right/top axes no longer wrap repeatedly and collapse the plot canvas.
- **Win32 mini-toolbar reactivation focus guard (`Suite 221c`)**: Guarded inline-edit reactivation focus handling on Windows so floating mini-toolbar interactions remain stable.
- **Hidden-desktop GUI QA & Windows CI parity**: Defaulted GUI verification scripts (`torigraph-dev` MCP `torigraph_launch`) to hidden-desktop execution, installed `BIZ UDPGothic` on Windows CI runners (`scripts/ci-install-biz-udpgothic.ps1`), and aligned `TORIGRAPH_PYTHON_EXECUTABLE` with Conda Python in `.github/workflows/release-windows.yml`.
- **Coverage & localization**: Expanded C++ automated regression coverage to **219 suites** (`1..221`, skipping `54` and `140`: `35` inline `1..35` + `184` modular `36..139` and `141..221`, across `148` translation units) and **`8,780` verified Japanese dictionary entries** (`libscidavis/src/i18n/ja_dictionary.tsv`). Release assets: `ToriGraph-1.1.0-win64-setup.exe`, `ToriGraph-1.1.0-win64-portable.zip`, and `SHA256SUMS.txt`.

### 日本語

#### ワンクリック直接グラフ編集・`GUI 1.0.0` インスペクタ・左右並列表示
- **ワンクリックの直接グラフ編集（`#2563EB` ホバー強調とポインタカーソル）**: グラフ上の各要素をクリックするだけで、Undo/Redo 対応のコンパクトな浮動カードから直接編集できます。
  - **4 辺のプロット枠（下 / 左 / 上 / 右）**: From/To スケール、主目盛り間隔、線幅、内向き目盛り、`Log10` を枠辺から直接変更。
  - **目盛り数値**: フォント、サイズ（4 軸一括同期オプション対応）、太字 / 斜体、色を直接設定。
  - **軸・グラフタイトル、凡例の各曲線行、テキスト注釈**: 凡例行のテキストと線/記号スタイル、およびリッチテキスト注釈（`x₂`・`x²`・ギリシャ文字 `αβγ`、フォント・サイズ・太字 / 斜体・色）をその場で編集。
- **自動展開オブジェクトマネージャ＋ライブプロパティインスペクタ**: `GUI 1.0.0` では、オブジェクトマネージャとライブプロパティインスペクタのドックが既定幅 `290 px` で展開された状態で起動し、ダイアログを開かずに曲線・軸・各要素を即座に調整できます。
- **重ならない `テーブル | グラフ` の左右並列タイル配置（`Suite 70c`）**: グラフ作成時に元テーブル（約 38%）とグラフ（約 62%）を重ならないよう左右に自動配置します。「**ウィンドウ → 左右に並べて表示**」または標準ツールバーの分割表示ボタン（`split-view` デュオトーンアイコン）からいつでも再配置できます。

#### 描画・フォーカス安全性・CI・品質保証
- **長い日本語軸タイトルの折り返し防止（`Suite 220`）**: 軸タイトルの既定 `Qt::TextWordWrap` を解除し、右軸・上軸の長い和文タイトルが意図せず多段折り返しされてキャンバスが潰れる不具合を修正しました。
- **Win32 ミニツールバー再アクティブ化時のフォーカス保護（`Suite 221c`）**: インライン編集中に再アクティブ化が起きた際のフォーカス制御を保護し、浮動ミニツールバー操作を安定化しました。
- **非表示デスクトップ既定の GUI 検証と Windows CI 整合**: GUI チェックスクリプトの既定起動を非表示デスクトップ（画面に窓を出さない起動）に変更し、Windows CI ランナーへ `BIZ UDPGothic` を導入（`scripts/ci-install-biz-udpgothic.ps1`）したほか、`.github/workflows/release-windows.yml` の `TORIGRAPH_PYTHON_EXECUTABLE` を Conda Python に統一しました。
- **テスト・辞書規模**: C++ 自動回帰テストを **219 スイート**（Suites `1..221`、`54`・`140` 欠番：インライン `35` スイート `1..35`＋モジュラー `184` スイート `36..139`・`141..221`、148 翻訳単位）へ拡張し、日本語辞書（`libscidavis/src/i18n/ja_dictionary.tsv`）は **`8,780` 項目** の検証済みエントリとなりました。配布アセットは `ToriGraph-1.1.0-win64-setup.exe`・`ToriGraph-1.1.0-win64-portable.zip`・`SHA256SUMS.txt` です。

---

## v1.0.1 (2026-12-14)

### English

#### Maintenance, Reliability & Regression Hardening (`53` New Suites: `167..219`)
- **Localization & accessibility**: Hardened live EN↔JA runtime retranslation and `accessibleName` synchronization across dialogs, dock buttons, menus, and toolbars (`Suite 183`, plus `Suites 186, 193, 205, 206, 209, 211, 214`).
- **Data import, mixed text & formulas**: Improved mixed-text export/paste, BOM stripping, comment escaping, Unicode blank-delimited pasting, CSV preamble detection, and Origin `.opj`/`.opju` date-column and formula import (`Suites 167, 174, 175, 179, 181, 211`).
- **Recalculation & OLE reload fidelity**: Fixed cross-table recalculation queues, exact table-name link resolution, scale/auto-legend healing after reload, linked top-axis spacing, and OLE graph-scope reload fidelity (`Suites 169, 191, 212, 213, 215`).
- **Fitting, statistics & PDF rendering**: Corrected weighted fit error scaling (`Suite 177`), kept `FitDialog` summary boxes compact and clear of legends across reload/recalc (`Suite 210`), fixed small-sample p-values (`Suite 173`), and fixed Japanese Arial PDF graph text rendering (`Suite 180`).
- **3D plots, auto-layout & UI/SDK fixes**: Hardened 3D framing/callouts and Arrhenius/Bode/DateTime/Double-Y auto-layout (`Suites 182, 192, 195, 197, 216, 217`), fixed undo/redo and ribbon/menu regressions (`Suites 187–218`), and synced Python SDK/RPC style-preset catalog entries with `to_pptx()` tilde path expansion (`Suite 184`).
- **Coverage**: Added **53 regression suites** (`167..219`), bringing `v1.0.1` coverage to **217 C++ suites** (`1..219`, skipping `54` and `140`, across `146` translation units).

### 日本語

#### 保守・信頼性強化（新規 `53` スイート：`167..219`）
- **バイリンガル切替・アクセシビリティ**: ダイアログ・ドックボタン・メニュー・ツールバーの実行時 EN↔JA 再翻訳と `accessibleName` 同期を強化しました（`Suite 183`、関連 `Suites 186, 193, 205, 206, 209, 211, 214`）。
- **データ取込・混在文字列・数式**: 混在文字列の書き出し/貼り付け、BOM 除去、コメントエスケープ、Unicode 空白区切り貼り付け、CSV 前書き判定、および Origin `.opj`/`.opju` の日時列・列数式インポートを改善しました（`Suites 167, 174, 175, 179, 181, 211`）。
- **再計算チェーン・OLE 再読込の忠実性**: 他テーブル間再計算のキュー処理、リンク先テーブル名の厳密解決、再読込後の軸範囲・凡例自動修復、連動上軸タイトル間隔、および OLE グラフスコープ再読込の整合性を修正しました（`Suites 169, 191, 212, 213, 215`）。
- **フィット・統計・PDF 日本語描画**: 重み付きフィットの誤差スケーリング修正（`Suite 177`）、再読込・再計算を通じた `FitDialog` 結果枠のコンパクト化と凡例回避（`Suite 210`）、小標本統計量の p 値修正（`Suite 173`）、および PDF グラフの日本語テキスト描画修正（`Suite 180`）を実施しました。
- **3D・自動レイアウト・UI/SDK 修正**: 3D 描画枠/コールアウトおよびアレニウス・Bode・日時・2 軸グラフの自動レイアウトを強化し（`Suites 182, 192, 195, 197, 216, 217`）、Undo/Redo・リボン・メニュー不具合（`Suites 187–218`）を修正するとともに、Python SDK/RPC のスタイルプリセットカタログ同期と `to_pptx()` のチルダパス展開（`Suite 184`）を行いました。
- **テスト規模**: 新規 **53 スイート**（`167..219`）を追加し、`v1.0.1` 時点で **217 スイート**（`1..219`、`54`・`140` 欠番、146 翻訳単位）となりました。

---

## v1.0.0 (2026-12-10)

> **Version numbering note**: `v1.0.0` marks the first **1.0** public major release of ToriGraph (superseding the earlier `v2.4.0`–`v3.0.1` pre-1.0 development series that still carried SciDAVis-lineage numbers).

### English

#### `GUI 1.0.0` Workspace & Localization
- **Default `GUI 1.0.0` interface**: ToriGraph now launches by default into **`GUI 1.0.0`**, featuring a context-sensitive classic menu bar (`File`, `Edit`, `View`, `Insert`, `Graph`, `Format`, `Data`, `Analysis`, `Statistics`, `Gadgets`, `Tools`, `Connectivity`, `Preferences`, `Window`, `Help`), 4-edge dockable and floatable toolbars (`Standard`, `Column`, `Format`, `ToriGraph`, `Tools`, `2D Graphs`, `Graph`, `Object Edit`), a collapsible left side rail (`Project Explorer`, `Results Log`, `Command Window`), and the `Object Manager` / `Graph Inspector` dock. Users can switch between `GUI 1.0.0` and the optional **ToriGraph Ribbon UI** anytime via **View → UI Style**, **Preferences**, or `--ui-style=<gui_1_0_0|torigraph>`, while non-persisting preview switches (`persist=false`) never overwrite saved settings.
- **Shortcut ergonomics & accessibility**: Added contextual `GUI 1.0.0` shortcuts (`Ctrl+J` for OLE PowerPoint copy with focus-aware `ScriptEdit`/`Note` routing, `Ctrl+Q` for column values on tables, `Ctrl+Y` for Nonlinear Curve Fit, `Ctrl+Shift+Z` for Redo, `Ctrl+K` for ASCII import and `Ctrl+Alt+K` for Command Palette, `Ctrl+G` for Go to Cell / Export Graph, `F4`/`F5`/`F7`/`F11`/`F12`, `Alt+1/2/3/8`, and single-key `2/3/4/6` 2D graph tools), expanded the Japanese localization dictionary to `8,714` verified entries with zero English leaks on toolbar/menu tooltips, and added disabled-reason tooltips across toolbars.
- **Documentation & Tutorial Video**: Updated the built-in `F1` Quick Guide (`manual/index.html` / `manual/index.en.html`), bilingual `README` / `docs/` hubs, and published the ~3-minute walkthrough video (`ToriGraph-1.0.0-Tutorial.mp4` on GitHub Releases `v1.0.0`).

#### Graphing, 2D/3D Rendering & Dialogs
- **`1.0.0` Journal Defaults & Snug Graph Windows**: New 2D graphs start with a 1 px square plot frame, 4 px major / 2 px minor inward ticks on all four sides, transparent canvas/layer backgrounds, Arial typography, data points drawn in front of axes, and snug graph windows fitted cleanly to layers (`fitPageToLayers`).
- **2D/3D Plots, Insets & Image Markers**: Added right-Y mapping and automatic legend/data avoidance for zoom insets on double-Y graphs, additive drop lines and stable column-backed curve labels, top-anchored error bars and labels on stacked and 100%-stacked bars, distinct stacked vs. 100%-stacked bar icons, Base64 XML persistence and `Ctrl+V` image paste for `ImageMarker`, live 3D OpenGL mesh/axis parity with export in `Graph3D`, non-overlapping fit callouts with preserved opaque backgrounds, wheel scrolling (`Shift+Wheel` horizontal, `Ctrl+Wheel` canvas zoom), and clean delimiter-trimmed multi-Y axis titles.
- **Dialog & Workflow Hardening**: Fixed `ErrDialog` and `PlotSetup` column-role handling (`yErr`/`xErr`), opened `PlotDialog` directly on the Colors/Contour tab when double-clicking spectrograms, preserved mm-page MDI geometry across `PlotDialog` Cancel/Undo, and unified X-Function dialog headers with per-link recalculation bars.

#### Worksheets, Formulas, Recalculation & Data Safety
- **Cross-table formula rewriting & `log(` migration**: Column insert, remove, and move operations automatically rewrite cross-table formula references (`col("SrcTbl/B")`, `tablecol`, `cell`) and update cleanly on Undo; added one-time `QSettings` migration for legacy `UserFunctions` `log(` formulas with `FormulaLogBase=10`.
- **Per-link recalculation (`Auto` / `Manual` / `None`)**: Independent recalculation mode per analysis/fit link (without mutating global modes), `[Stale - ...]` markers on dirty manual links, and graphless worksheet `RecalcLink` persistence across `.sciprj` reload.
- **Numeric-column mixed text & formatting**: Preserved non-numeric tokens inside numeric columns across cell edits, row insertions, sorting, copy/paste, Undo/Redo, and `.sciprj` round-trip, with automatic numeric/text paste conversion and explicit `Default`, `Decimal Places`, `Significant Digits`, `Engineering`, and thousands-separator column formats. Default new worksheet column short names follow `A, B, C, ...`, and CSV/XLSX headers populate Long Name cleanly.
- **Project/template header carries the schema version**: Saved `.sciprj` projects and templates now begin with `SciDAVis 3.0.1 project file …` (the schema version) instead of `SciDAVis 1.0.0 …`, so SciDAVis 3.0.x and earlier ToriGraph builds read the line cap/join/custom dash fields and the relative 3D zoom correctly instead of shifting the curve settings. Such older versions still interpret column formulas their own way: `log()` is not read as the base-10 logarithm and `cell(row, col)` takes their argument order.

#### Auto-Updater & Quality Assurance
- **GitHub Releases Auto-Updater**: Enhanced `AutoUpdater` with companion `SHA256SUMS.txt` / `<asset>.sha256` manifest parsing, exact asset checksum matching, 24-hour startup check throttling, `ConfigDialog` **Software Updates** controls, and **Help → Check for Updates…**; hardened `PythonAutomationServer` mid-handler client disconnect safety; expanded C++ automated regression coverage to **164 suites** (`1..166`, skipping `54` and `140`, across `93` translation units).
- **TCP RPC limits before `rpc.auth`**: When the JSON-RPC server listens on TCP (the fallback when the named pipe is unavailable), a connection that has not authenticated may send only one request line of up to 8 KiB and must authenticate within 10 s; at most 16 such connections (64 in all) are accepted. Previously every unauthenticated connection could make ToriGraph buffer up to 64 MiB, with no limit on the number of connections. The named pipe and authenticated SDK clients are unchanged.

### 日本語

#### `GUI 1.0.0` ワークスペースとバイリンガル対応
- **`GUI 1.0.0` を標準 UI として採用**: 起動時の既定インターフェースを **`GUI 1.0.0`** とし、コンテキスト連動のクラシックメニューバー、上下左右 4 辺の着脱・フローティング対応ツールバー（標準・列・書式・ToriGraph・ツール・2D グラフ・グラフ・オブジェクト編集）、左サイドレール（プロジェクトエクスプローラ・結果ログ・コマンドウィンドウ）、および右側のオブジェクトマネージャ / グラフインスペクタドックを備えました。「表示 → UI スタイル」「環境設定」、または `--ui-style=<gui_1_0_0|torigraph>` からいつでも **ToriGraph リボン UI** と切り替えられ、`persist=false` のプレビュー切替では保存済み設定を上書きしません。
- **操作性と日本語品質の向上**: `GUI 1.0.0` の文脈に応じたショートカット体系（`Ctrl+J` の PowerPoint OLE コピーとスクリプト編集時のフォーカス連携、`Ctrl+Q` の列値設定、`Ctrl+Y` の非線形フィット、`Ctrl+Shift+Z` のやり直し、`Ctrl+K` の ASCII 取込、`Ctrl+Alt+K` のコマンド検索、`F4`/`F5`/`F7`/`F11`/`F12`、`Alt+1/2/3/8`、グラフ上の `2/3/4/6` ツールなど）を整備し、日本語辞書を `8,714` 項目へ拡充するとともに無効操作の理由ツールチップを追加しました。
- **ドキュメントとチュートリアル動画**: 内蔵 `F1` かんたんガイド（`manual/index.html` / `manual/index.en.html`）および `README` / `docs/` を v1.0.0 対応へ全面刷新し、約 3 分のチュートリアル動画（GitHub Releases `v1.0.0` の `ToriGraph-1.0.0-Tutorial.mp4`）を公開しました。

#### 2D/3D 描画・グラフ機能・ダイアログ改善
- **`1.0.0` 論文既定体裁とぴったりサイズ枠**: 新規 2D グラフの既定値を 1 px 正方形枠・四辺内向き目盛り（主 4 px / 副 2 px）・透明背景・Arial フォント・軸前面データ描画とし、グラフウィンドウをレイヤー外接サイズに合わせてコンパクトに開くようにしました。
- **インセット・棒グラフ・3D・画像貼り付け**: 2 軸グラフでの拡大インセット右軸対応と凡例/データ自動回避、ドロップラインの加算適用と安定したラベル列参照、積み上げ/100% 積み上げ棒グラフの上端エラーバー・ラベルと識別しやすいアイコン、Base64 XML 保存と `Ctrl+V` 貼り付けに対応した `ImageMarker`、`Graph3D` のライブ OpenGL 描画とエクスポート一致、フィット結果注釈の自動回避と不透明背景保持、マウスホイールでのページスクロール / `Ctrl`+ホイールでのキャンバス拡大縮小を実現しました。
- **ダイアログ堅牢化**: 誤差棒ダイアログ・作図設定の `yErr`/`xErr` 判定、スペクトログラムのダブルクリック時カラー/等高線タブ直開き、`PlotDialog` キャンセル/Undo 時の mm ページ幾何保持、X-Function ダイアログのヘッダとリンク単位再計算バーの統一を行いました。

#### ワークシート・数式・再計算・データ安全性
- **他テーブル参照数式の自動書き換えと `log(` 移行**: 列の挿入・削除・移動および Undo に合わせて `col("SrcTbl/B")`・`tablecol`・`cell` などの他テーブル参照を自動更新し、旧 `UserFunctions` の `log(` 表記を初回起動時に安全に移行する仕組み（`FormulaLogBase=10`）を追加しました。
- **リンク単位の再計算モード**: 解析・フィットリンクごとに独立した再計算モード（自動 / 手動 / なし）を保持し、手動リンクの更新待ちを `[Stale - ...]` マーカーで保護するとともに、グラフを伴わないワークシート間 `RecalcLink` の `.sciprj` 保存・復元に対応しました。
- **数値列での混在文字列保持と書式設定**: 数値列に入力された注記文字列をセル編集・行挿入・ソート・コピー/貼り付け・Undo/Redo・`.sciprj` 保存を通じて保持し、貼り付け時の数値/文字列自動判定および桁区切り・有効数字・指数表記などの数値書式を拡充しました。新規表の既定列名は `A, B, C, ...`、CSV/XLSX のヘッダ行は Long Name へ格納されます。
- **保存ファイルの見出しをスキーマ版に**: `.sciprj` プロジェクトとテンプレートの先頭行を `SciDAVis 1.0.0 …` から `SciDAVis 3.0.1 project file …`（スキーマ版）に改め、SciDAVis 3.0.x や以前の ToriGraph が曲線の線端・角の結合・破線と 3D の相対拡大率を正しく読むようにした（以前は曲線の設定が順にずれた）。ただし旧版（3.0.x）で新しいファイルを開くと、列数式の `log()` の意味（常用対数）と `cell(行, 列)` の引数順は旧版の解釈になる。

#### 自動アップデータと品質保証
- **GitHub Releases 自動アップデータ**: `SHA256SUMS.txt` / `.sha256` チェックサム一覧の取得・照合、起動時チェックの 24 時間間隔制限、「環境設定」の「ソフトウェアの更新」欄と「ヘルプ → アップデートを確認…」を強化し、`PythonAutomationServer` の通信途中切断耐性を改善するとともに、C++ 自動回帰テストを **164 スイート**（Suites `1..166`、`54`・`140` 欠番、93 翻訳単位）へ拡張しました。
- **TCP RPC の認証前の制限**: JSON-RPC サーバを TCP で待ち受けるとき（名前付きパイプが使えないときの代替）、`rpc.auth` を済ませていない接続は 8 KiB までの 1 行しか送れず、10 秒以内に認証しないと切断する。認証前の接続は 16 本（全体で 64 本）まで。以前は認証前の接続 1 本ごとに 64 MiB まで受信データをため込み、接続数にも上限がなかった。名前付きパイプと認証済みの SDK クライアントの動作は変わらない。

---

## v3.0.1 (2026-12-01) *(Pre-1.0 Development Milestone)*

### Visual Defaults & Inspector
- **Transparent graph backgrounds by default**: New graphs now default to no fill (0% opacity white) for both layer and canvas backgrounds (`497c9d07`).
- **Data points drawn in front of axes**: Added a per-layer option (enabled by default for new graphs) to draw data points above axis lines and ticks; existing legacy projects without this flag open with it disabled to preserve their saved appearance (`9f219ae1`).
- **Frame-based Plot Details geometry**: Measured Plot Details position and size relative to the plot frame rather than the outer bounding box including axis labels, and sized the dialog so controls stay unclipped (`9ab3e943`).
- **Tick length controls in Graph Inspector**: Added Major and Minor Tick Length fields to the Axis tab of the Graph Inspector dock (`17a4616f`).

### Fixes
- **100% zoom export precision**: Stored the 100% zoom frame in integer pixels so exporting after Undo/Redo no longer shifts by 1 px (`ba774c3b`).

---

## v3.0.0 (2026-12-01)

### Graphing, Presets & UI
- **New scientific plot types**: Added error bands, color-mapped scatter, histogram + cumulative curve, lognormal and Gumbel probability plots, 2D density (2D histogram), and XRD pole figures (Schmidt / Wulff / MRD).
- **Default palette & custom presets**: Set `ToriGraph Standard` (black + Okabe–Ito colorblind-safe colors) as the default curve palette; added per-user editable/persistent style presets (`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`); updated `lab_slide_83mm` (83.3×83.3 mm, 12.9 pt Arial) to render at 140% (= 18 pt) when placed in slides.
- **Unified modern UI & built-in Quick Guide**: Streamlined the light-theme ribbon + dock workspace (narrow-width collapse/minimize, `Ctrl+K` Command Palette, 2-stage `F11` Focus HUD with slide-over worksheet drawer, keyboard navigation for mini-toolbar and graph elements, `Ctrl`+drag proportional font scaling, `Ctrl`+wheel page zoom), and bundled the bilingual `F1` Quick Guide (`manual/index.html` / `manual/index.en.html`).

### PowerPoint OLE & Zero-COM `.pptx`
- **GUI "Send to PowerPoint…" & `to_pptx()` hardening**: Added native OpenXML `.pptx` export from the GUI (`PptxExport`) and hardened Python `to_pptx()` to preserve existing PowerPoint sections, animations, and manual layout on idempotent `alt_text` updates, reject Strict OOXML, and enforce 128 MB stream / 256 MB CFB guards with safe fallback.
- **Clipboard & COM OLE reliability**: Unified PowerPoint clipboard copy (`Embed Source` + EMF + DIB + PNG) with screen-matched vector rendering, and hardened `OleServer` load/save handling for legacy DIBs, malformed EMFs, missing metadata, and abnormal-exit recovery.

### Data Import, Workbooks & Settings
- **Native `.xlsx` / `.xlsm` multi-sheet importer**: Built-in Excel workbook import without external libraries, supporting 3-row Long Name / Units / Comments detection and Excel 1900/1904 dates.
- **Multi-sheet Workbooks**: Added tabbed multi-sheet workbook windows alongside single tables.
- **Import, formula & undo robustness**: Fixed timezone-independent datetime conversion, European decimal commas, circular column formula detection, Dynamic Recalculation curve-name preservation across cell edits, and graph/curve/legend restoration on table/column Undo.
- **Settings transfer & lab defaults**: Added **Export / Import / Reset Settings** (`.ini`) and `torigraph-lab-defaults.ini` beside `ToriGraph.exe`.

### Analysis, Numerics & Python SDK
- **Fitting & materials science accuracy**: Fixed histogram bin-center X coordinates, scale-independent nonlinear/surface fit convergence & `R²`, global fit KKT boundary checks, `t`-distribution confidence intervals, tensile elastic/Considère detection, and tube-specific XRD Kα2 stripping.
- **JSON-RPC 2.0 & `torigraph` SDK**: Stabilized the 236-method (`ping` + 235 dotted methods across 12 domains) RPC surface, added `py.typed`, fixed `to_python_script()` curve index fidelity, cross-stack `app.undo()`/`redo()`, `workbook` APIs, and `app.batch()` rollback.

### Build, Updater & Quality Assurance
- **Developer workflow & verification**: Split C++ sources and `ole_test` into modular suites (`1..124` excluding `54`, 123 suites across 52 translation units), added `scripts/dev.ps1` (PCH, `sccache`, parallel CTest, MSVC ASan, `check_static_hygiene.py`, Python `pytest-xdist` + Hypothesis + visual regression), enforced single-source versioning (`check_version.py`), and pinned CI to netlib BLAS on `windows-2022`.
- **Auto-updater**: Added URL allow-list, mandatory SHA-256 verification, Windows Authenticode (`WinVerifyTrust`) checks with manual download fallback for unsigned builds, and PowerShell 7 launch compatibility.

---

## v2.4.0 (2026-11-21)

- **20 built-in materials science sample datasets**: Expanded sample datasets and multi-window project packs focusing on tensile testing, work-hardening, XRD, spectroscopy, EIS, and reliability analysis.
- **All-in-One Windows Installer**: Introduced the per-user Inno Setup 6 installer (`ToriGraph-<version>-win64-setup.exe`) bundling Qt 5 / GSL / muParser runtimes, `ToriGraph.Graph.1` OLE registration, offline `torigraph` Python wheel, `.sciprj` file association, and GitHub Releases auto-updater.
- **Materials Science Workbench & Origin Import**: Built-in `.opju` (CPYUA/ZIP) importer alongside `-DORIGIN_IMPORT=ON` (`.opj`/`.ogw`/`.ogm`/`.ogg`/`.org`), MultiPeakFit (11 profiles, 5 baselines incl. ALS), Dynamic Recalculation ("Green Lock"), and `F(x)=` worksheet formulas.
- **Bilingual UI, OLE & Python SDK Foundation**: Shipped full English / Japanese live-switchable UI (`ja_dictionary.tsv`), ribbon + Graph Inspector dock, EMF+ Dual anti-aliased OLE output with double-click parity, and the zero-dependency Python JSON-RPC 2.0 SDK (`torigraph`) with Zero-COM `to_pptx()`.

---

## Compatibility & Migration Notes / 互換性に関する注意

### English Summary
- **Default `GUI 1.0.0` workspace (`v1.0.0+`)**: New installs and first-run profiles start in **`GUI 1.0.0`** (classic menu bar + 4-edge toolbars). Switch back to the optional Ribbon UI anytime from **View → UI Style → ToriGraph UI (Ribbon)**, **Preferences**, or `--ui-style=torigraph`.
- **Worksheet `A, B, C` short names & `log(` migration (`v1.0.0+`)**: Newly created worksheets and CSV/XLSX imports use `A, B, C, ...` short names and store descriptive column headers in **Long Name**; legacy `UserFunctions` `log(` formulas are migrated once with `FormulaLogBase=10`.
- **Timezone-independent datetime conversion**: Converting between DateTime and Numeric columns (or reading DateTime as numeric in formulas) now uses wall-clock `1970-01-01 00:00` without applying local PC timezone offsets. On a JST (UTC+9) machine, numeric values converted in older builds are `0.375` days (9 hours) smaller than in `v3.0.0+` (e.g., `2024-03-01 00:00` was `19782.625`, now `19783`). Saved cell values in existing `.sciprj` files load unchanged; if you convert legacy numeric columns back to DateTime on a JST system, add `0.375` first or reconvert from the original DateTime data.
- **Histogram curve X at bin centers (`v3.0.0+`)**: Histogram curve X coordinates moved from the bin left edge to the bin center. Bar positions and axis ranges are unchanged, while curve fits (such as Gaussian peak centers), `graph.get_info` `x_min`/`x_max`, copied/exported curve data, and Data Reader readouts shift right by half a bin width.
- **Non-persisting headless & batch sessions (`v3.0.0+`)**: Running with `--headless`, default `tg.launch()`, or `batch` mode no longer overwrites your persisted GUI preferences (UI language, recent projects, default plot styles). `launch(language=...)` applies only for that session.
- **Transparent backgrounds, data-in-front & Plot Details geometry (`v3.0.1+`)**: New graphs default to transparent layer/canvas backgrounds and draw data points in front of axis lines/ticks (`setDataInFront(true)`). Legacy projects saved without this flag open with it off to preserve their appearance. Plot Details position and size now reference the graph frame rather than the outer bounding box including labels.

### 日本語（互換性に関する注意）
- **`GUI 1.0.0` の標準採用（`v1.0.0+`）**: 新規環境および初回起動時の標準インターフェースが **`GUI 1.0.0`**（クラシックメニュー＋4 辺ツールバー）になりました。従来のリボン UI を使いたい場合は、「表示 → UI スタイル → ToriGraph UI (リボン)」「環境設定」、または `--ui-style=torigraph` からいつでも切り替えられます。
- **ワークシートの既定列名 `A, B, C` と `log(` 移行（`v1.0.0+`）**: 新規ワークシートおよび CSV/XLSX 読込時の列短縮名は `A, B, C, ...` となり、元のヘッダ名は **ロングネーム**（Long Name）へ格納されます。旧 `UserFunctions` の `log(` 式は `FormulaLogBase=10` として初回起動時に一度だけ移行されます。
- **日時と数値の換算（タイムゾーン非依存化）**: 日時と数値の換算（日時列 ⇄ 数値列の型変換、列の数式で日時列を数として読むとき）は、これまで PC のタイムゾーンに依存していましたが、現在は壁時計の `1970-01-01 00:00` を基準にゾーンを使わずに換算します。日本時間（UTC+9）の PC では、旧版で日時から換算した数値は新版より `0.375` 日（9 時間）小さくなります（例：`2024-03-01 00:00` は旧版 `19782.625`、新版 `19783`）。旧版で保存したプロジェクトのセルの値は読み込んでも変わりません。旧版で日時から数値に換算して保存した列を新版で日時に戻すと 9 時間ずれた時刻になるため、必要なら数値列に `0.375` を足してから日時に戻すか、元の日時データから換算し直してください。
- **ヒストグラム曲線の X 座標（ビン中心化・`v3.0.0+`）**: ヒストグラムの曲線の点の X は、ビンの左端からビンの中心に変わりました。棒の位置と見た目、軸範囲は変わりません。曲線へのフィット（Gauss などの中心）、`graph.get_info` の `x_min`/`x_max`、曲線のデータのコピー・書き出し・データ読み取りツールの値は、半ビン分右（中心）になります。
- **ヘッドレス・batch セッションでの設定非保存（`v3.0.0+`）**: ヘッドレス（`--headless`、Python SDK の `tg.launch` の既定）と `batch` のセッションは、利用者の設定（言語、最近使ったプロジェクト、新しいグラフの既定の体裁など）を保存しません。`launch(language=...)` の言語もその起動中だけ有効になります。
- **背景透明化・データ点手前描画・プロットの詳細の枠基準化（`v3.0.1+`）**: 3.0.1 から、新規グラフのレイヤー背景とキャンバス背景は塗りつぶしなし（透明）が既定になり、データ点を軸の枠・目盛りより手前に描く設定（既定オン）が加わりました。この設定を持たない旧版のプロジェクトはオフで開き、保存時の見た目を保ちます。「プロットの詳細」の位置とサイズは、ラベルを含む全体ではなくグラフの枠を基準にした値になりました。

---

## Historical Upstream Changelog (SciDAVis)

=== Release 2.1 ===
- Qt4 support was dropped

=== Release 1.26 ===
- Added simplified and traditional Chinese translations, courtesy of Anbang Li and Wen Li
- Updated Czech translation from Pavel Fric
- some bugs were fixed

=== Release 1.25 ===
- added support for Qt 5.x;
- liborigin updated;
- some bugs were fixed;
- color picker for symbol edge and fill colors was enhanced
- Color settings are saved as hex values in .sciprj files

=== Release 1.23 - 2018-06-04 ===
- Bug fix release;
- added Python 3 support
- dropped Qt3 support
- Russian translation updated
- Origin import support updated

# The events below are more for historical reference than for recording changes in SciDAVis

# Changelog between versions 1.D1 and 1.22

=== Release 1.22 - 2017-10-22 ===
- Bug fix release;
- add calculation and display of curve integral

=== Release 1.21 - 2017-08-08 ===
- Bug fix release

=== Release 1.18 - 2017-06-21 ===
- Bug fix release

=== Release 1.17 - 2017-05-31 ===
- Bug fix release

=== Release 1.14 - 2016-07-28 ===
- Bug fix release;
- new numbering format

=== Release 1.D13 - 2016-06-05 ===
- Bug fix release

=== Release 1.D9 - 2015-11-24 ===
- Bug fix release

=== Release 1.D8 - 2014-07-23 ===
- Bug fix release

=== Release 1.D5 - 2014-02-15 ===
- Bug fix release

=== Release 1.D4 - 2014-01-25 ===
- Bug fix release

=== Release 1.D1 - 2013-12-27 ===
- Bug fix release;
- New project leader;
- new numbering format;
- version bump

# Changelog before SciDAVis 1.D1

=== Release 0.2.4, 2010-03-12 ===
Most important changes (since 0.2.3)
- Some parts of the Python API have been marked as deprecated and generate warnings when used. This
  may be a bit unusual for a bugfix release; on the other hand, they won't be removed any time soon
  and inserting the deprecation warnings now will give everyone as much time as possible for getting
  accustomed to the API we're moving towards.
  Most prominently,
    Table.cell(column,row) and
	 Table.setCell(column,row,value)
  are deprecated in favour of
    Table.column(column - 1).valueAt(row - 1) and
    Table.column(column - 1).setValueAt(row - 1, value)
  (note that the column/row INDICES DIFFER BY ONE!); the same goes for
    Table.text(c,r) -> Table.column(c - 1).textAt(r - 1) and
    Table.setText(c,r,text) -> Table.column(c - 1).setTextAt(r - 1,text).
  This serves multiple purposes. It simplifies the interfaces by grouping all functionality specific
  to a certain column in the Column class; it allows column objects to be stored and passed around;
  and it moves from the unconventional 1-based indexing to the more conventional 0-based indexing.
  Future additions to the API will increasingly make use of the columns-as-objects paradigm.
- lots of bugfixes, again including crashes
- fixed compatibility issues with Qt 4.6 and SIP 4.9
- performance improvements
- substantially improved support for plots involving date/time data
- added two Czech translations: a default one by Pavel Fric (feedback requested via
  http://fripohled.blogspot.com) and an alternative one by Jan Helebrant
- updated Spanish translation, thanks to Mauricio Troviano; Brazilian Portuguese translation, thanks
  to Fellyp do Nascimento; and German translation
- fixed and extended many parts of the API for Python scripts, including the new methods
    Layer.pickPoint()
	 MDIWindow.clone()
	 Folder.save(filename)
	 newGraph(string)
	 Layer.printDialog()
	 Graph.printDialog()
	 Layer.setRightTitle(string)
	 Layer.setTopTitle(string)
	 Layer.grid() # => returns an instance of the new class Grid
	 Layer.insertFunctionCurve(formula,from=0,to=1,points=100,title="")
	 Layer.insertPolarCurve(radial_formula,angular_formula,from=0,to=2*pi,parameter="t",points=100,title="")
	 Layer.insertParametricCurve(x_formal,y_formula,from=0,to=1,parameter="t",points=100,title="")
	 Matrix.recalculate()
  the constants QwtPlot.yLeft, QwtPlot.yRight, QwtPlot.xBottom, QwtPlot.xTop for specifying axes
  and the Grid class
- multiple graphs can have active tools simultaneously
- based on user feedback, the default behaviour when importing ASCII files has been changed to
  interpret the data as numeric (only applies to fresh installations of SciDAVis)
- automatic resizing of table rows for multi-line cells intentionally dropped, because this seems
to be rarely needed and has a huge impact on performance for large tables

=== Release 0.2.3, 2009-07-05 ===
Most important changes (since 0.2.2)
- fixed many more bugs, including various crashes
- performance improvements
- improved pasting of cells from OpenOffice.org Calc and KSpread into tables
- Brazilian Portuguese and German translations improved
- Some build system fixes for building on MacOS X Tiger and detecting lupdate-qt4/lupdate
- now also compatible with Qwt 5.2.0
- main window remembers size from the last session instead of always displaying maximized
- added the following methods to the Python interface:
    MDIWindow.name()
	 MDIWindow.setName(string)
	 Note.text()
	 Note.setText(string)
	 Note.executeAll()
	 Note.setAutoexec(bool)
	 Note.exportASCII(filename)
	 Note.importASCII(filename)

=== Release 0.2.2, 2009-04-19 ===
Most important changes (since 0.2.1)
- added Brazilian Portuguese translation by Fellype do Nascimento
- fixed opening of legacy files with non-numeric data
- fixed various crashes
- fixed importing of numeric data as new rows or overwriting the current table
- fixed various issues with invalid/empty cells
- implemented a more sophisticated file-saving protocol, which is supposed to
  protect against data loss in the event of a system crash shortly after saving
  the file; see
  http://bugs.launchpad.net/ubuntu/+source/linux/+bug/317781/comments/54
- performance improvements
- Python function Table.importASCII() reimplemented, which was missing in
  SciDAVis 0.2.0 and 0.2.1.

=== Release 0.2.1, 2009-03-09 ===
Most important changes (since 0.2.0)
- fixed saving of project files with function/fit curves
- fixed opening of backup copy on discovery of a corrupt project file
- Spanish translation update by Mauricio Troviano
- fixed several regressions introduced by the table/matrix rewrites in 0.2.0
- added per mille and per ten thousand signs to SymbolDialog
- compatibility problems between SIP versions triggers a warning instead of a
  crash (happens sometimes when SIP version at runtime differs from the one
  used at compile time)

=== Release 0.2.0, 2009-02-14 ===
Most important changes (since 0.1.4)
- multi-level undo/redo for all operations on
  tables and matrices
- many operations on tables and matrices now support
  non-contiguous selections
- the important options/controls for matrices
  and tables are now integrated in a sidebar
  of control tabs which make working with
  column or matrix based data much more
  convenient (almost no more opening and closing of
  dialogs necessary)
- tables now support different formulas
  for each cell
- numeric values are now stored independent of
  their textual representation, i.e., you don't
  lose data when hiding decimal digits
- formula edit mode: tables feature a new
  mode which allows the user to individually edit
  the formula for each cell 
- invalid cells: tables now mark cells without
  input as invalid rather than treating them
  as 0; these cells are ignored in plots
- date/time values are now internally stored
  as QDateTime objects which opens up many
  new possibilities of date/time manipulation 
  using PyQt/Python scripting
- many bug fixes

=== Release 0.1.4, 2009-02-08 ===
Most important changes (since 0.1.3)

- Weighted linear and polynomial fits required actual weights
 (1/sigma^2) to be specified in place of standard errors, while all others
 (as well as error bar plots) needed the standard errors themselves.
 Solution:  Switched everything to using standard errors, eliminating the term
				"weighting" from the GUI and most of the source code.
 Rationale: Avoid confusion for users, especially given the previous
				inconsistent treatment of the matter. Avoid confusion for
				devs. Arbitrary weights don't work naturally with non-linear fits;
				and they almost certainly lead to nonsensical error estimates of
				results (unless you _really_ know what you're doing, in which case
				you can simply specify 1/sqrt(weight) as standard error).

- Fixed estimation of parameter errors in case of non-linear fitting with
  unknown Y errors.

- Fixed computation of R^2 in case of known Y errors.

- Fixed handling of parameters in fit curve formulas as well as constant
  fit parameters; both of which used naive string-substitution; i.e. if
  you used parameter names which appeared elsewhere as substrings of other
  parameter names or functions, you'd get weird errors. Unfortunately, the fix
  makes non-linear fitting with user-supplied formulas a bit slower; hopefully,
  we'll come up with a Really Good Solution(tm) for one of the next major
  releases.

- Fixed problem with FFT filters which could lead to incorrect results:
  Cutoffs could fall between real and imaginary part of a Fourier component,
  producing a reduced amplitude and bogus phase at this point.

- Fixed crash when creating bargraph with errorbars.

- New Russian translation by f0ma.

- Ported the hack that prevents axes gaps in graph vector exports
  (eps, pdf, svg) from QtiPlot.

- Numerous small tweaks and bug fixes.

=== Release 0.2.0-beta1, 2008-08-10 ===
Most important changes (since 0.1.3)
- multi-level undo/redo for all operations on
  tables and matrices
- many operations on tables and matrices now support
  non-contiguous selections
- the important options/controls for matrices
  and tables are now integrated in a sidebar
  of control tabs which make working with
  column or matrix based data much more
  convenient (almost no more opening and closing of
  dialogs necessary)
- tables now support different formulas
  for each cell
- numeric values are now stored independent of
  their textual representation, i.e., you don't
  lose data when hiding decimal digits
- date/time values are now internally stored
  as QDateTime objects which opens up many
  new possibilities of date/time manipulation 
  using PyQt/Python scripting

Known issues (to be fixed until 0.2.0 stable):
- the Python bindings for the new table
  features are not finished yet
- there is currently no way to display which
  formula has been assigned to which cell
  in a table
- the date/time column functionality has
  not been completely integrated and may
  lead to empty plots in many cases

=== Release 0.1.3, 2008-04-19 ===
Most important changes (since 0.1.2)
- page orientation for PDF/EPS export can now be chosen manually
- executing script code now gives a visual feedback
- new Windows installer
- many improvements to make compilation and Linux packaging easier
- fixed graph duplication
- fixed unnecessary graph rescaling
- several other bugs fixed

=== Release 0.1.2, 2008-02-03 ===
Most important changes (since 0.1.1)
- fixed crash when changing the type of a curve
- fixed crash when plotting an empty table
- fixed the fit wizard which did not accept function definition
- fixed pasting into tables
- fixed some other minor issues

=== Release 0.1.1, 2007-12-21 ===
Most important changes (since 0.1.0)
- several bugs fixed

=== Release 0.1.0, 2007-08-05 ===
Most important changes (since QtiPlot 0.9-rc2):
- improved handling of custom decimal separators
- many improvements/additions to Python scripting
- improved user interface: restructured menus and tool bars, several restructured dialogs
- script window removed since notes offer the same capabilities
- more stable project loading/saving
- easier ASCII import/export, improved appending of projects and Origin graphs
- lots of small improvements and bug fixes
- export to eps and pdf without large white borders

---
name: torigraph-gui-qa
description: ToriGraphの実ウィンドウGUI操作・レイアウト検査・複数解像度/DPI目視確認・回帰記録（GuiEventRecorder）を行うときに使う。「GUIを操作して確認して」「ボタンやダイアログを実機でテストして」「レイアウト崩れや見切れを調べて」「UIの回帰テストを作って」が合図。
---

# ToriGraph GUI 実機 QA・自動操作手順

## 1. 安全条件（必読）

- 開発ビルドの起動時は必ず `TORIGRAPH_NO_OLE_REGISTER=1` と隔離 INI（`TORIGRAPH_SETTINGS_INI`）を使い、ユーザーのインストール済み `ToriGraph.Graph.1` 登録や個人設定を上書きしない。
- `torigraph_launch`（`torigraph-dev` MCP）は既定でこれらを自動設定する。
- ユーザーが開いている PowerPoint / Origin / 他アプリを強制終了したりクリックしたりしない。`windows-uia` MCP の入力操作（`uia_click` / `uia_drag` / `uia_type_keys`）は必ず対象 `ToriGraph.exe` の `pid` または `hwnd` を指定して実行する。

## 2. 2つの MCP サーバーの使い分け

1. **`torigraph-dev` MCP（Qt 内部木・高速・安定・第一選択）**:
   - `torigraph_launch(headless=False)` で可視ウィンドウ付きで起動する。
   - `torigraph_gui_tree` で Qt ウィジェット階層・`objectName`・矩形・`GuiEventRecorder` ターゲット記述子を取得する。
   - `torigraph_gui_click` / `torigraph_gui_key` でボタン・タブ・入力欄・ショートカットを操作する。
   - `torigraph_gui_layout_lint` でグラフページの文字はみ出し・見切れ・重なり（`LayoutLint`）を数値検査する。
   - `torigraph_gui_screenshot` でメイン窓・アクティブ窓・特定 `objectName` ウィジェットを PNG 保存し、`read_file` 等で目視確認する。
   - `torigraph_gui_replay` で操作記録 JSON を再生する。
2. **`windows-uia` MCP（OS レベル実マウス・ネイティブダイアログ・目視補完）**:
   - OS ファイルダイアログ、ポップアップメニューの位置、実マウスホバー/ドラッグ、PowerPoint OLE 連携など Qt 内部だけでは追えない挙動を確認する。
   - `uia_list_windows(pid=...)` → `uia_tree(pid=...)` → `uia_click(pid=..., ...)` / `uia_drag(pid=..., ...)` → `uia_screenshot(pid=...)` の順で使う。
   - ライブ検査ツールとして `FlaUInspect` も利用可能（PATH に導入済み）。

## 3. 推奨検証フロー（解像度・DPI・状態確認）

1. **起動**: `torigraph_launch(headless=False, width=1280, height=860)`。
2. **レイアウト・外観確認**:
   - 狭幅（`911x760`）、標準（`1280x860`）、広幅（`1920x1080`）にリサイズして、リボン折りたたみ・インスペクタ・ステータスバーの切れや横はみ出しを `torigraph_gui_screenshot` で撮影し目視確認する。
   - 高 DPI 確認時は `QT_FONT_DPI=144`（150%）等でも崩れないか検証する。
3. **操作通し確認**:
   - データ作成／サンプル開く → グラフ作成 → インスペクタ／ミニツールバー／ダイアログ操作 → Undo / Redo（`Ctrl+Z` / `Ctrl+Y`）→ `torigraph_gui_layout_lint` → `torigraph_close`。
4. **ウィジェット命名規約（開発時）**:
   - 新規または修正した主要ボタン・タブ・入力欄・ダイアログには必ず一意な `setObjectName(...)` と分かりやすい `setAccessibleName(...)` を付与する。これにより `gui.click` / `GuiEventRecorder` と Windows UIA（`AutomationId`）の両方が日本語文言の変更で壊れなくなる。

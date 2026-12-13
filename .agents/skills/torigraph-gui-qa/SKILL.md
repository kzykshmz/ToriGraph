---
name: torigraph-gui-qa
description: ToriGraphの実ウィンドウGUI操作・レイアウト検査・複数解像度/DPI目視確認・回帰記録（GuiEventRecorder）を行うときに使う。「GUIを操作して確認して」「ボタンやダイアログを実機でテストして」「レイアウト崩れや見切れを調べて」「UIの回帰テストを作って」が合図。
---

# ToriGraph GUI 実機 QA・自動操作手順

## 0. 既定は「窓を出さない」（2026-12-13 清水の指示）

GUI チェックは、できるだけユーザーの画面に窓を出さずに行う。`torigraph_launch` の既定 `display="hidden"` は、Windows の見えない別デスクトップ（`WinSta0\ToriGraphQA`）の上で ToriGraph を**通常の GUI モード**で起動する。ユーザーの画面には何も出ず、マウス・キーボードも奪わない。それでいて、メニュー・ドック・オブジェクトマネージャ・案内表示・ダイアログは普段の画面と同じに作られ、`torigraph_gui_screenshot` で撮れる。

| `display` | 画面に出るか | 使う場面 |
|---|---|---|
| `hidden`（既定） | 出ない | 外観・レイアウト・操作の確認のほとんど。まずこれを使う |
| `headless` | 出ない | SDK の計算・出力だけを見るとき。`--headless` はダイアログを出さず、オブジェクトマネージャや空のワークシートの案内など一部の GUI を作らないので、外観の確認には向かない |
| `visible` | 出る | 下の「画面に出す必要があるもの」だけ。使う前に、窓を出すことをユーザーに一言伝える |

**画面に出す必要があるもの**（`hidden` ではできない）:
- `windows-uia` MCP による操作・検査（UI Automation は、ユーザーが見ているデスクトップにしか届かない）
- 実際のマウスでのホバー・ドラッグ、OS のファイルダイアログなどのネイティブダイアログ、ポップアップメニューの画面上の位置
- PowerPoint の OLE 連携、モニター間の移動や DPI の切り替え

ほかに、次の点に気をつける。
- **`target="screen"` は使わない。** 画面全体を撮る指定で、`hidden` でも `headless` でも真っ黒になる。窓は `main` / `active` / 窓の objectName で撮る。
- `hidden` では窓が前面に来ないので、`active` がダイアログではなくメイン窓を返すことがある。ダイアログは `torigraph_gui_tree(window="all", max_depth=0)` で一覧し、objectName か窓のタイトルを `target` に渡して撮る。
- `gui.click` で押したボタンが、自動操作中はダイアログを開かないように作られている場合がある（例: オブジェクトマネージャの「詳細設定…」）。これは `visible` でも同じなので、表示方式のせいにしない。
- 起動する exe は、既定でリポジトリの開発版（`D:\agy\ToriGraph\build\scidavis\ToriGraph.exe`）。環境変数 `TORIGRAPH_EXE` はインストール版を指しているので、それを調べたいときだけ `exe_path` で明示する。戻り値の `exe_path` と `display` を必ず確かめる。
- ユーザーが離れた場所から見ていることがあるので、要点の画像は `SendUserFile` で送る。

## 1. 安全条件（必読）

- 開発ビルドの起動時は必ず `TORIGRAPH_NO_OLE_REGISTER=1` と隔離 INI（`TORIGRAPH_SETTINGS_INI`）を使い、ユーザーのインストール済み `ToriGraph.Graph.1` 登録や個人設定を上書きしない。
- `torigraph_launch`（`torigraph-dev` MCP）は既定でこれらを自動設定する。
- 終わったら必ず `torigraph_close` で閉じる。`hidden` の窓はユーザーから見えないので、閉じ忘れると気づかれないまま残る。
- ユーザーが開いている PowerPoint / Origin / 他アプリを強制終了したりクリックしたりしない。`windows-uia` MCP の入力操作（`uia_click` / `uia_drag` / `uia_type_keys`）は必ず対象 `ToriGraph.exe` の `pid` または `hwnd` を指定して実行する。

## 2. 2つの MCP サーバーの使い分け

1. **`torigraph-dev` MCP（Qt 内部木・高速・安定・第一選択）**:
   - `torigraph_launch(width=1280, height=860, language="ja")` で、見えないデスクトップに起動する（`display="hidden"` が既定）。
   - `torigraph_gui_tree` で Qt ウィジェット階層・`objectName`・矩形・`GuiEventRecorder` ターゲット記述子を取得する。
   - `torigraph_gui_click` / `torigraph_gui_key` でボタン・タブ・入力欄・ショートカットを操作する。
   - `torigraph_gui_layout_lint` でグラフページの文字はみ出し・見切れ・重なり（`LayoutLint`）を数値検査する。
   - `torigraph_gui_screenshot` でメイン窓・アクティブ窓・特定 `objectName` ウィジェットを PNG 保存し、`Read` で目視確認する。
   - `torigraph_gui_replay` で操作記録 JSON を再生する。
2. **`windows-uia` MCP（OS レベル実マウス・ネイティブダイアログ・目視補完）**:
   - `torigraph_launch(display="visible")` で起動したときだけ使える。
   - OS ファイルダイアログ、ポップアップメニューの位置、実マウスホバー/ドラッグ、PowerPoint OLE 連携など Qt 内部だけでは追えない挙動を確認する。
   - `uia_list_windows(pid=...)` → `uia_tree(pid=...)` → `uia_click(pid=..., ...)` / `uia_drag(pid=..., ...)` → `uia_screenshot(pid=...)` の順で使う。
   - ライブ検査ツールとして `FlaUInspect` も利用可能（PATH に導入済み）。

## 3. 推奨検証フロー（解像度・DPI・状態確認）

1. **起動**: `torigraph_launch(width=1280, height=860, language="ja")`。戻り値の `display` が `hidden`、`exe_path` が開発版であることを確かめる。
2. **レイアウト・外観確認**:
   - 狭幅（`911x760`）、標準（`1280x860`）、広幅（`1920x1080`）にリサイズして、リボン折りたたみ・インスペクタ・ステータスバーの切れや横はみ出しを `torigraph_gui_screenshot` で撮影し目視確認する。
   - 高 DPI 確認時は `QT_FONT_DPI=144`（150%）等でも崩れないか検証する。
3. **操作通し確認**:
   - データ作成／サンプル開く → グラフ作成 → インスペクタ／ミニツールバー／ダイアログ操作 → Undo / Redo（`Ctrl+Z` / `Ctrl+Y`）→ `torigraph_gui_layout_lint` → `torigraph_close`。
4. **画面に出す確認が要るとき**: 0 節の「画面に出す必要があるもの」に当たる項目だけを、最後にまとめて `display="visible"` で確かめる。
5. **ウィジェット命名規約（開発時）**:
   - 新規または修正した主要ボタン・タブ・入力欄・ダイアログには必ず一意な `setObjectName(...)` と分かりやすい `setAccessibleName(...)` を付与する。これにより `gui.click` / `GuiEventRecorder` と Windows UIA（`AutomationId`）の両方が日本語文言の変更で壊れなくなる。

## 4. MCP サーバーの所在

本体はリポジトリ外の `D:\agy\mcp-servers\torigraph-dev\`（git 管理外）。`server.py` と、見えないデスクトップでの起動を受け持つ `hidden_desktop.py` がある。2026-12-13 の変更前の版は `server.py.bak-20261213`。コードを変えたら、Claude Code の MCP サーバーを再起動するまで反映されない。

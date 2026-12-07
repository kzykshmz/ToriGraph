# ToriGraph 開発・GUI操作・解析ツール導入まとめ（2026-12-08）

## 1. 概要・目的

ToriGraph の開発および実ウィンドウでの GUI 操作・視覚確認・クラッシュ調査を Antigravity と Claude Code の両方からシームレスに行えるようにするため、以下を一括導入・検証した。

- **実ウィンドウ GUI 操作・目視検証基盤**: Qt 内部木ベース（`torigraph-dev` MCP）と OS 実マウス・UI Automation ベース（`windows-uia` MCP）の 2 系統を整備。
- **C++ / Qt 開発・デバッグ基盤**: `cdb.exe` / WinDbg、`clangd`、`FlaUInspect`、`pwsh`、`fd`、および Python 視覚／UIA パッケージを統一導入。
- **Worktree 開発対応**: `scripts/dev.ps1` が git worktree 内でもメインリポジトリの `.deps` / `.tools` を自動解決するよう修正。
- **Antigravity / Claude Code / Codex 共用化**: 両 MCP サーバーを双方の設定に登録し、ToriGraph 用スキル全 6 本を `~/.claude/skills/` 経由で共用化。

---

## 2. PC 側ツール & Python 環境の追加一覧

### 2-1. winget で導入した開発・GUI 検査ツール

| ツール / パッケージ ID | バージョン | 配置先 / 確認パス | 用途 |
|---|---|---|---|
| `Microsoft.WinDbg` | 1.2612.1001.0 | `WinDbgX.exe`（WindowsApps）<br>`C:\Program Files\WindowsApps\Microsoft.WinDbg_1.2612.1001.0_x64__8wekyb3d8bbwe\amd64\cdb.exe`（10.0.29708.1000） | MiniDump (`.dmp`) ＋ 分離 `.pdb` の自動／対話解析 |
| `LLVM.LLVM` | 23.1.7 | `C:\Program Files\LLVM\bin\clangd.exe`（User `PATH` 末尾に追加） | `compile_commands.json` を使った C++ 補完・定義ジャンプ |
| `FlaUI.FlaUInspect` | 3.0.0 | `C:\Users\ikkou\AppData\Local\Microsoft\WinGet\Packages\FlaUI.FlaUInspect_Microsoft.Winget.Source_8wekyb3d8bbwe\FlaUInspect.exe` | Windows UI Automation ツリーのライブ検査 |
| `Microsoft.PowerShell` | 7.7.0.0 | `C:\Users\ikkou\AppData\Local\Microsoft\WindowsApps\pwsh.exe` | UTF-8 対応のモダン PowerShell |
| `sharkdp.fd` | 10.5.2 | `C:\Users\ikkou\AppData\Local\Microsoft\WinGet\Packages\sharkdp.fd_Microsoft.Winget.Source_8wekyb3d8bbwe\fd-v10.5.2-x86_64-pc-windows-msvc\fd.exe` | 大規模ツリーでの高速ファイル検索 |

### 2-2. Python 3.11 追加パッケージ

`C:\Users\ikkou\AppData\Local\Programs\Python\Python311\python.exe` へ導入（`ALL OK` で import 検証済み）：

- **視覚回帰テスト用**: `Pillow` (13.0.0)、`scikit-image` (0.26.0)
- **Windows GUI 自動化・画面取得用**: `pywinauto` (0.6.9)、`uiautomation` (2.0.29)、`mss` (10.2.0)、`psutil` (7.2.2)（依存の `comtypes` / `scipy` / `imageio` / `tifffile` / `networkx` 等含む）

---

## 3. ToriGraph リポジトリ変更一覧

作業ブランチ: `torigraph_gui_plugins`（ベースを壊れたマージコミット `78e0622e` からクリーンな `main` `f52ad789` へ切り替え済み。`D:\agy\ToriGraph` 側の作業ツリーは未変更、`git push` 未実施）。

### 3-1. 変更ファイル（`git diff --stat`: 11 files, +1194 / -51 lines）

| ファイル | 変更内容 |
|---|---|
| `scripts/dev.ps1` | `Resolve-SharedRepoDir` を追加し、worktree 内に `.deps` / `.tools` が無い場合は `git rev-parse --git-common-dir` 経由でメインリポジトリ側のディレクトリを自動参照。 |
| `libscidavis/src/GuiEventRecorder.h` / `.cpp` | `GuiEventRecorder::grabScreenshot()` を public static 化し、`main` / `active` / `screen` / プロジェクト窓名に加え、任意ウィジェットの `objectName` 指定キャプチャに対応。 |
| `libscidavis/src/PythonAutomationServer_GuiReplay.cpp` | 新規 JSON-RPC 5 メソッド（`gui.tree`, `gui.click`, `gui.key`, `gui.screenshot`, `gui.layout_lint`）を実装。 |
| `libscidavis/src/PythonAutomationServer.cpp` | 上記 5 メソッドを `kApiCatalogSpecs`（RPC カタログ）へ登録。 |
| `python/torigraph/client.py` | `Session` に型注釈付きメソッド `gui_tree()`, `gui_click()`, `gui_key()`, `gui_screenshot()`, `gui_layout_lint()` を追加。 |
| `python/tests/test_gui_replay_sdk.py` | 上記 5 メソッドの RPC 名・パラメータ・絶対パス変換を検証するユニットテストを追加。 |
| `scidavis/src/ole_test_common.h` | `runSuite136GuiIntrospectionRpc` を宣言。 |
| `scidavis/src/ole_test.cpp` | `kModularSuites[]` とヘルプメッセージ範囲（`36..136`）に Suite 136 を登録。 |
| `scidavis/CMakeLists.txt` | `OLE_TEST_SRCS` に `src/ole_test_suites_136.cpp` を追加し、`RANGE 36 136` へ更新。 |
| `AGENTS.md` | テストスイート範囲の表記を `36..136` に更新。 |

### 3-2. 新規追加ファイル

- `scidavis/src/ole_test_suites_136.cpp`: Suite 136（`gui.tree`, `gui.click`, `gui.key`, `gui.screenshot`, `gui.layout_lint` の C++ 回帰テスト 5 項目 `136a`〜`136e`）。
- `.agents/skills/torigraph-gui-qa/SKILL.md`: 実ウィンドウ GUI QA・レイアウト検査・`objectName`/`accessibleName` 命名規約スキル。
- `.agents/skills/torigraph-crash-triage/SKILL.md`: `.dmp` ＋ 分離 `.pdb` の `cdb.exe` / WinDbgX 解析手順スキル。
- 本ドキュメント: `docs/ToriGraph_開発GUIツール導入まとめ_2026-12-08.md`。

---

## 4. 新規ローカル MCP サーバー 2 本（`D:\agy\mcp-servers\`）

どちらも Python 3.11 標準ライブラリの stdio JSON-RPC 2.0 サーバーとして実装（`ruff check` 通過済み）。

### 4-1. `torigraph-dev`（`D:\agy\mcp-servers\torigraph-dev\server.py`）

開発ビルドの起動・Qt 内部ウィジェット木検査・イベント操作・LayoutLint・クラッシュ解析を担当する。起動時は常に `TORIGRAPH_NO_OLE_REGISTER=1` と隔離 INI（`TORIGRAPH_SETTINGS_INI`）を強制し、実機登録とユーザー設定を保護する。

- `torigraph_launch` / `torigraph_close`
- `torigraph_rpc`
- `torigraph_gui_tree` / `torigraph_gui_click` / `torigraph_gui_key` / `torigraph_gui_replay`
- `torigraph_gui_screenshot` / `torigraph_gui_layout_lint`
- `torigraph_crash_triage`（`cdb.exe` で最新 `.dmp` に `!analyze -v; .ecxr; kp 30; q` を実行）

### 4-2. `windows-uia`（`D:\agy\mcp-servers\windows-uia\server.py`）

OS レベルのウィンドウ検査・実マウス・実キーボード操作を担当する。起動時に Per-Monitor DPI Aware V2 (`SetProcessDpiAwarenessContext(-4)`) を有効化し、すべての入力系ツールで対象プロセスの **`pid` または `hwnd` 指定を必須化**して誤操作を防ぐ。

- `uia_list_windows` / `uia_tree`
- `uia_click` / `uia_drag` / `uia_type_keys`
- `uia_screenshot`（`mss` で撮影し、画面ロックや非対話セッション等で `BitBlt` が失敗する場合は Win32 `PrintWindow(..., PW_RENDERFULLCONTENT)` へ自動フォールバック）

---

## 5. Antigravity / Claude Code / Codex 共用設定

### 5-1. MCP 設定ファイル

以下の設定ファイルに `torigraph-dev` と `windows-uia` を同一構成で登録済み（いずれも事前バックアップ `.bak-torigraph-mcp` を保存）。

- **Antigravity**: `C:\Users\ikkou\.gemini\config\mcp_config.json`
- **Claude Code（アクティブプロファイル `CLAUDE_CONFIG_DIR`）**: `C:\Users\ikkou\AppData\Local\ContextSwitcherClaudeWinData\profiles\大学アカウント\cli-data\.claude.json`
- **Claude Code（既定パス）**: `C:\Users\ikkou\.claude.json`、`C:\Users\ikkou\.claude\.claude.json`

### 5-2. スキル共有構成

- `C:\Users\ikkou\.claude\skills\` 配下に ToriGraph 用スキル全 6 本を配置：
  - 実体コピー: `torigraph-gui-qa`、`torigraph-crash-triage`（`C:\Users\ikkou\.agents\skills\` にもジャンクション作成済み）
  - ジャンクション（実体: `D:\agy\ToriGraph\.agents\skills\*`）: `torigraph-build-verify`、`torigraph-figures`、`torigraph-origin-parity`、`torigraph-phone-notify`
- アクティブプロファイル `cli-data\skills` は既に `C:\Users\ikkou\.claude\skills` へのジャンクションになっており、Claude Code 上でも全 6 スキルがそのまま利用可能。

---

## 6. 検証結果と既知の注記

| 検証項目 | 結果 | 備考 |
|---|---|---|
| `scripts/dev.ps1 build` | **PASS** | worktree 上で共有 `.deps`/`.tools` 解決により `ToriGraph.exe` / `scidavis_ole_test.exe` をビルド成功 |
| `scripts/dev.ps1 test -Suite 133,136` | **PASS** | Suite 133・Suite 136 ともに全項目通過 |
| `scripts/dev.ps1 smoke` | **PASS** | `3 passed in 8.26s` |
| `scripts/dev.ps1 lint` | **PASS** | バージョン整合 (`3.0.1`)、日本語辞書 7,977 項目、静的衛生、Ruff 全通過 |
| `scripts/dev.ps1 py-test` | **131 passed / 1 failed** | `test_gui_replay_sdk.py`・`test_visual_regression.py` を含む 131 件が PASS。失敗 1 件は `test_09_round3_critic_regressions`（3D PNG サイズ判定）で、`D:\agy\ToriGraph\build\scidavis\ToriGraph.exe` でも同一箇所で失敗する既存の環境/3D描画依存事象 |
| `ruff check`（MCP サーバー 2 本） | **PASS** | エラー 0 件 |
| `claude mcp get torigraph-dev` / `windows-uia` | **PASS** | 両方とも `Status: √ Connected` |
| 両 MCP サーバー stdio JSON-RPC E2E 検証 | **PASS** | `torigraph_launch` → `table.create` + `plot.xy` → `gui_tree` (11件) → `gui_screenshot` (1280×860) → `gui_layout_lint` (17要素, clean=True) → `uia_list_windows` (3窓) → `uia_tree` (37ノード) → `uia_screenshot` (1296×899) → `torigraph_close` すべて通過（一時 PNG 削除済み） |

---

## 7. 今後の運用・注意点

1. **新しいセッションから有効**: Antigravity / Claude Code ともに設定再読込（新規チャット・新規 CLI 起動）から `torigraph-dev` / `windows-uia` MCP ツールと全 6 スキルが利用できます。
2. **マージ時のスイート番号注意**: `D:\agy\ToriGraph` の未コミット作業ツリーに別機能の `ole_test_suites_136.cpp`〜`138.cpp` が存在するため、将来 `torigraph_gui_plugins` ブランチを統合する際は `main` 側の採番に合わせてスイート番号を調整してください（例: `139`）。
3. **復元用バックアップ**: 設定変更前のファイルは各設定ファイルと同ディレクトリに `*.bak-torigraph-mcp` として残してあります。

# ToriGraph 高速デバッグ基盤の仕様と運用ガイド

ToriGraph（`d:\agy\ToriGraph`）では、不具合の種類に応じて重い全件ビルドや全件回帰テストを毎回回さずに原因を特定できるよう、静的検査・分割増分ビルド・モジュラー C++ スイート・ライブ GUI RPC/UIA・ASan・MiniDump トリアージの 6 階層で構成された高速デバッグ基盤を整備している。

---

## 1. 6 階層のデバッグループと所要時間

不具合の切り分けは、原則として下の表の軽い段階から着手し、修正後の回帰確認だけ上の階層へ進む。

| 階層 | 対象となる不具合・目的 | 主なコマンド / ツール | 所要時間の目安 |
|---|---|---|---|
| **L0: 静的・辞書検査** | バージョン整合、日本語用語揺れ、静的衛生違反、Python 構文 | `scripts/dev.ps1 lint` / `cppcheck` / `tidy` | 約 3〜5 秒 |
| **L1: 単一スイート増分検証** | 特定機能（UI・描画・フィッティング・入出力・JSON-RPC）の修正検証 | `dev.ps1 build -TestOnly` → `dev.ps1 test -NoBuild -Suite <N>` | ビルド数秒〜 ＋ 実行 1〜5 秒 |
| **L2: 起動・終了スモーク** | `main.cpp` の初期化、リボン構築、終了処理、RPC 起動時の落下 | `scripts/dev.ps1 smoke` | 約 8 秒 |
| **L3: ライブ GUI 検査** | レイアウト見切れ、QSS 崩れ、フォーカス遷移、実画面クリック反応 | `torigraph-dev` MCP（補完で `windows-uia` MCP） | 1 操作 50〜150 ms |
| **L4: メモリ・クラッシュ解析** | Use-After-Free、ヒープ境界外、実機クラッシュのソース行特定 | `dev.ps1 asan -Suite <N>` / `torigraph_crash_triage` (`cdb.exe`) | 数秒（増分ビルド後） |
| **L5: 統合並列ゲート** | 全 145 C++ スイート＋Python SDK 132 件＋ASan の一括回帰 | `dev.ps1 test -Parallel -NoBuild` / `dev.ps1 gate-parallel` | C++ 全件 約 150 秒 / Py 約 100 秒 |

---

## 2. 高速インクリメンタルビルド仕様

ビルド構成と MSVC 環境の初期化は [scripts/dev.ps1](../scripts/dev.ps1) とルート [CMakeLists.txt](../CMakeLists.txt) に集約されている。手作業で Visual Studio 環境変数や Qt DLL パスを組み立てず、`dev.ps1` を経由することで以下の高速化と安全性が自動的に効く。

### 2.1 Ninja ＋ PCH ＋ `/Z7` 分離 PDB

- プリコンパイル済みヘッダー（`TORIGRAPH_ENABLE_PCH=ON`）を有効にし、Ninja で翻訳単位を並列コンパイルする。
- MSVC のデバッグ情報形式には `/Z7`（オブジェクトファイル内埋め込み）を採用しているため、並列ビルド時に `mspdbsrv.exe` のロック競合が起きない。リンク時には Release 構成でも `/DEBUG /OPT:REF /OPT:ICF` が渡され、`build/scidavis/ToriGraph.pdb` および `build/scidavis/scidavis_ole_test.pdb` として分離シンボルが出力される。

### 2.2 `-TestOnly` と `-NoBuild` による無駄な再リンク省略

```powershell
# テスト実行ファイルのみ増分ビルド（ToriGraph.exe と fitPlugins を再リンクしない）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build -TestOnly

# ビルドを省略して対象スイートのみ即実行
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 138,139
```

- `-TestOnly` を指定すると `--target scidavis_ole_test` のみがビルドされる。
- 既にビルド済みバイナリがある状態でスイート番号を切り替えて連続実行するときは `-NoBuild` を付けると CMake 起動を省ける。

### 2.3 日本語 MSVC でのヘッダー依存追跡保護

- 日本語環境の `cl.exe` は `/showIncludes` の接頭辞を `メモ: インクルード ファイル:` として出力するため、[scripts/dev.ps1](../scripts/dev.ps1) は `VSLANG=1033` と `chcp 932` でビルドプロセスを起動して文字化けを防ぐ。
- 一部のランチャー環境（`sccache` と PCH の併用）で `/showIncludes` 出力が欠落すると Ninja がヘッダー依存を記録できず、古いオブジェクト残存による起動クラッシュにつながる。そのため [CMakeLists.txt](../CMakeLists.txt) が構成時に `ToriGraphShowIncludesProbe` を実行し、ランチャー経由の出力接頭辞が素の `cl` と異なる場合はランチャーを自動無効化して正確な再ビルドを優先する。

### 2.4 並列ワークツリーと専用 `-BuildDir`

- 複数エージェントで並列作業する際は `-BuildDir build-worker1` のように出力先を分け、共有 `build/` への同時書き込みを避ける。
- git worktree 内に `.deps` や `.tools` が無い場合でも、`scripts/dev.ps1` 内の `Resolve-SharedRepoDir` が `git rev-parse --git-common-dir` 経由でメインリポジトリ側の共有依存ディレクトリを自動参照する。

---

## 3. C++ モジュラースイートの高速実行と隔離

回帰テスト実行ファイル `scidavis_ole_test.exe`（[ole_test.cpp](../scidavis/src/ole_test.cpp)、[ole_test_common.h](../scidavis/src/ole_test_common.h)、[scidavis/CMakeLists.txt](../scidavis/CMakeLists.txt)）は 74 の翻訳単位に分割されている。1 つの機能スイートを編集しても該当 `.cpp` ファイルだけの再コンパイルでテストバイナリを更新できる。

### 3.1 スイートの絞り込み実行

```powershell
# 登録済みモジュラースイート一覧を確認（現在 36..139, 141..147 の 110 モジュラー + 1..35 インライン = 計 145 スイート）
.\build\scidavis\scidavis_ole_test.exe --list-suites

# 特定スイートのみ実行
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 78
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 128,144,146

# インラインスイート（1..35）のみ実行
.\build\scidavis\scidavis_ole_test.exe --legacy-only
```

### 3.2 スイート間の設定隔離とデバッグ用一時ファイル保全

- **設定の自動ロールバック**: 各スイート実行前に一時 INI（`TORIGRAPH_SETTINGS_INI`）が割り当てられ、`SuiteSettingsBaseline` によりスイート間で前回のグラフ設定（`2DPlots/LastGraphSettings` 等）が漏れないようリセットされる。意図的に設定を引き継ぐ挙動を確認したい場合は `TORIGRAPH_TEST_NO_SETTINGS_ISOLATION=1` を設定する。
- **失敗時の成果物保持**: テストが失敗したとき、または環境変数 `TORIGRAPH_TEST_KEEP_TEMP=1` を設定したときは、一時フォルダ（`%TEMP%\torigraph_ole_test_*`）が削除されずにログへ出力される。生成された `.opju`、`.tgp`、`.pptx`、`.png` をそのまま開いて原因を確認できる。
- **非対話ガード**: 自動実行中は `torigraph_noninteractive` と `torigraph_automated_test` プロパティにより、確認ダイアログでプロセスが停止するのを防ぐ。

### 3.3 クリップボード排他つき 8 バケット並列実行

`scripts/dev.ps1 test -Parallel`（既定 `-Jobs 8`）は、Win32 クリップボードを共有するスイート群（インライン `1..35` およびモジュラー `47, 48, 51, 56, 59, 60, 61, 68, 71, 73, 75, 117, 120, 137`）を `bucket-0` にまとめて直列実行しつつ、残りの独立スイートを `bucket-1`〜`bucket-7` に分散して並列プロセス実行する。これにより全 145 スイートを約 150 秒で完了でき、失敗時は該当バケットの標準出力・標準エラーのみが表示される。

---

## 4. 実ウィンドウのライブ GUI デバッグ（MCP / JSON-RPC）

外観の崩れ、QSS 適用漏れ、文字見切れ、フォーカス挙動などは、C++ テストを書く前に起動中の `ToriGraph.exe` へ JSON-RPC 2.0 経由で直接命令を送ってその場で確かめるのが最も速い。

### 4.1 `torigraph-dev` MCP（Qt 内部木ベース・第一選択）

C++ 側実装は [PythonAutomationServer_GuiReplay.cpp](../libscidavis/src/PythonAutomationServer_GuiReplay.cpp) と `GuiEventRecorder` にあり、1 操作あたり数十〜百ミリ秒程度で結果が返る。

1. **起動と環境分離**: `torigraph_launch(headless=False, width=1280, height=860, language="ja", isolated_ini=True)` で実ウィンドウを起動する。既定で `TORIGRAPH_NO_OLE_REGISTER=1` と一時 INI が注入される。
2. **データ投入**: `torigraph_rpc` から `table.create`・`plot.xy`・`app.open_sample` 等を呼び出し、手操作なしで再現状態を即座に作る。
3. **ウィジェット探索・操作**: `torigraph_gui_tree`（`gui.tree`）で可視ウィジェットの `objectName`・クラス・矩形 `rect`・`target` 記述子を取得し、`torigraph_gui_click`（`gui.click`）や `torigraph_gui_key`（`gui.key`）で操作する。部分座標をクリックする際は `x`, `y` パラメータを個別に渡す。
4. **レイアウト数値検査と目視確認**: `torigraph_gui_layout_lint`（`gui.layout_lint`）でグラフページの文字重なり・枠外はみ出しを定量検査し、`torigraph_gui_screenshot`（`gui.screenshot`）でメイン窓・アクティブ窓・特定 `objectName` ウィジェットを PNG 保存して目視確認する。
5. **記録再生**: `GuiEventRecorder` の操作記録 JSON を `torigraph_gui_replay`（`gui.replay`）でウェイトなし（`speed=0.0`）再生できる。

UI 実装時は主要なボタン・タブ・入力欄・ダイアログに一意な `setObjectName(...)` と `setAccessibleName(...)` を付与しておくことで、日英の文言変更に左右されない高速なセレクタ参照と Windows UI Automation 参照が可能になる。

### 4.2 `windows-uia` MCP（OS 実マウス・ネイティブダイアログ補完）

OS のファイル保存ダイアログ、ウィンドウ枠外のポップアップメニュー位置、実マウスによるホバーやドラッグなど Qt 内部木だけで追跡しづらい現象は、`windows-uia` MCP（`uia_list_windows` → `uia_tree` → `uia_click` / `uia_drag` / `uia_type_keys` → `uia_screenshot`）で補完する。他アプリへの誤爆を防ぐため、入力系ツールはすべて対象 `ToriGraph.exe` の `pid` または `hwnd` 指定を必須としている。ライブ構造の確認には `FlaUInspect.exe` も利用できる。

---

## 5. メモリ安全性・起動確認・クラッシュダンプ解析

### 5.1 起動・終了スモークテスト（`dev.ps1 smoke`）

`scidavis_ole_test.exe` は [main.cpp](../scidavis/src/main.cpp) を経由しないため、アプリケーション起動時の初期化や終了時クリーンアップでのクラッシュは [test_app_launch_smoke.py](../python/tests/test_app_launch_smoke.py) で早期検出する。ヘッドレス起動・可視ウィンドウ起動・Python SDK `tg.launch` の 3 パターンが約 8 秒で完了し、`dev.ps1 gate` および `gate-parallel` では全件テストの前に実行して早期失敗させる構成になっている。

### 5.2 MSVC AddressSanitizer 検証（`dev.ps1 asan`）

ポインタ寿命、ダイアログ破棄順、Undo/Redo、ヒープ破壊の調査には、通常ビルドと分離された `build-asan/` を使う。

```powershell
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 asan -Suite 136,137,138,139
```

`CMakeLists.txt` の `TORIGRAPH_SANITIZE_ADDRESS=ON` オプションにより `/fsanitize=address /Z7 /bigobj` でビルドされ、`ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:allocator_may_return_null=1` で対象スイートだけを即時に検証できる。

### 5.3 MiniDump ＋ 分離 PDB 自動トリアージ

実行中の `ToriGraph.exe` がクラッシュすると、[CrashHandler.cpp](../libscidavis/src/CrashHandler.cpp) が `%LOCALAPPDATA%\ToriGraph\CrashDumps\ToriGraph-*.dmp`（`TORIGRAPH_CRASH_DUMP_DIR` 指定時はそのフォルダ）にミニダンプを保存する。`TORIGRAPH_DISABLE_CRASH_DUMP` が `0` 以外のときは無効化される。

解析は次のいずれかで行う。

1. **`torigraph-dev` MCP**: `torigraph_crash_triage(pdb_dir="D:/agy/ToriGraph/build/scidavis")` を呼ぶと、最新 `.dmp` を選んで `cdb.exe` で `!analyze -v; .ecxr; kp 30; q` を自動実行する。
2. **CLI から直接 `cdb.exe` / `WinDbgX.exe` を起動**:

```powershell
$cdb = (Get-AppxPackage -Name '*WinDbg*' | Select-Object -First 1).InstallLocation + "\amd64\cdb.exe"
$dmp = (Get-ChildItem "$env:LOCALAPPDATA\ToriGraph\CrashDumps\ToriGraph-*.dmp" | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
$pdb = "D:\agy\ToriGraph\build\scidavis"
& $cdb -z $dmp -y "$pdb;srv*" -c "!analyze -v; .ecxr; kp 30; q"
```

PDB はビルドごとに GUID で実行ファイルと結びつくため、必ず**クラッシュしたバイナリに対応するビルドディレクトリ**（Release なら `build\scidavis`、ASan なら `build-asan\scidavis`）をシンボルパスへ指定する。

---

## 6. デバッグ時の安全・再現性条件

高速デバッグと並列テストを安全に回すため、スクリプトおよび MCP サーバーは以下の環境分離を常時強制している。

| 環境変数・規約 | 目的 |
|---|---|
| `TORIGRAPH_NO_OLE_REGISTER=1` | 開発・テスト実行時にインストール済み `ToriGraph.Graph.1`（`HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}`）を上書きしない。 |
| `TORIGRAPH_SETTINGS_INI=<temp.ini>` | テストや MCP セッションごとに設定ファイルを分離し、ユーザー設定の汚染とスイート間干渉を防ぐ。 |
| `QT_OPENGL=software` / `QT_OPENGL_DLL` | バンドル済み `opengl32sw.dll` を明示指定し、ヘッドレスやバックグラウンド実行時でも 3D/OpenGL コンテキスト生成を安定させる。 |
| `QT_FONT_DPI=96` | ホストのディスプレイ拡大率によるピクセル差を防ぎ、視覚回帰テストとレイアウト検査の再現性を保つ（高 DPI 確認時のみ `144` 等を明示）。 |
| PowerPoint / Origin 非干渉 | デバッグや自動テストから既存の `POWERPNT.EXE` や Origin を強制終了せず、OLE `.pptx` 検証には Zero-COM 実装（`PptxExport.cpp` / `torigraph.pptx`）のみを使う。 |

# ToriGraph 高速デバッグ基盤の仕様と運用ガイド

ToriGraph（`d:\agy\ToriGraph`）では、不具合の種類に応じて重い全件ビルドや全件回帰テストを毎回回さずに原因を特定できるよう、静的検査・分割増分ビルド・モジュラー C++ スイート・ライブ GUI RPC/UIA・ASan・MiniDump トリアージの 6 階層で構成された高速デバッグ基盤を整備している。

---

## 1. 6 階層のデバッグループと所要時間

不具合の切り分けは、原則として下の表の軽い段階から着手し、修正後の回帰確認だけ上の階層へ進む。

| 階層 | 対象となる不具合・目的 | 主なコマンド / ツール | 所要時間の目安 |
|---|---|---|---|
| **L0: 静的・辞書検査** | バージョン整合、日本語用語揺れ、静的衛生違反、Python 構文 | `scripts/dev.ps1 lint` / `cppcheck` / `tidy` | 約 3〜5 秒 |
| **L1: 単一スイート増分検証** | 特定機能（UI・描画・フィッティング・入出力・JSON-RPC）の修正検証 | `dev.ps1 build -TestOnly` → `dev.ps1 test -NoBuild -Suite <N>` | ビルド数秒〜 ＋ 実行 1〜5 秒 |
| **L2: 起動・終了スモーク** | `main.cpp` の初期化、リボン構築、終了処理、RPC 起動時の落下 | `scripts/dev.ps1 smoke` | 約 12 秒 |
| **L3: ライブ GUI 検査** | レイアウト見切れ、QSS 崩れ、フォーカス遷移、実画面クリック反応 | `torigraph-dev` MCP（補完で `windows-uia` MCP） | 1 操作 50〜150 ms |
| **L4: メモリ・クラッシュ解析** | Use-After-Free、ヒープ境界外、実機クラッシュのソース行特定 | `dev.ps1 asan -Suite <N>` / `torigraph_crash_triage` (`cdb.exe`) | 数秒（増分ビルド後） |
| **L5: 統合並列ゲート** | 全 146 C++ スイート＋Python SDK 136 件＋ASan の一括回帰 | `dev.ps1 test -Parallel -NoBuild` / `dev.ps1 gate-parallel` | C++ 全件 約 150 秒 / Py 約 100 秒 |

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

# テスト実行ファイルを増分ビルドしてから対象スイートを実行（既定）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 138,139

# ビルドを省略して対象スイートのみ即実行
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 138,139
```

- `-TestOnly` を指定すると `--target scidavis_ole_test` のみがビルドされる。
- `test` は既定で実行前に `build -TestOnly` 相当の増分ビルドを行うので、ソースを直した直後でも古いバイナリを検査しない（変更が無ければ Ninja は数秒で終わる）。
- 既にビルド済みバイナリがある状態でスイート番号を切り替えて連続実行するときは `-NoBuild` を付けると CMake 起動を省ける（実行ファイルが無いときだけはビルドする）。`gate` / `gate-parallel` は先にビルドを済ませてから `-NoBuild` でテストを呼ぶ。

### 2.3 日本語 MSVC でのヘッダー依存追跡保護

- 日本語環境の `cl.exe` は `/showIncludes` の接頭辞を `メモ: インクルード ファイル:` として出力するため、[scripts/dev.ps1](../scripts/dev.ps1) は `VSLANG=1033` と `chcp 932` でビルドプロセスを起動して文字化けを防ぐ。
- 一部のランチャー環境（`sccache` と PCH の併用）で `/showIncludes` 出力が欠落すると Ninja がヘッダー依存を記録できず、古いオブジェクト残存による起動クラッシュにつながる。そのため [CMakeLists.txt](../CMakeLists.txt) が構成時に `ToriGraphShowIncludesProbe` を実行し、ランチャー経由の出力接頭辞が素の `cl` と異なる場合はランチャーを自動無効化して正確な再ビルドを優先する。

### 2.4 並列ワークツリーと専用 `-BuildDir`

- 複数エージェントで並列作業する際は `-BuildDir build-worker1` のように出力先を分け、共有 `build/` への同時書き込みを避ける。
- 同じ `build/` を共有したままテストだけを並行で回すときは、必ず `test -NoBuild` を使う。`test` は既定で増分ビルドするので、未ビルドの変更があると片方が実行中の `scidavis_ole_test.exe` を再リンクしようとして LNK1104 で止まる。
- git worktree 内に `.deps` や `.tools` が無い場合でも、`scripts/dev.ps1` 内の `Resolve-SharedRepoDir` が `git rev-parse --git-common-dir` 経由でメインリポジトリ側の共有依存ディレクトリを自動参照する。

---

## 3. C++ モジュラースイートの高速実行と隔離

回帰テスト実行ファイル `scidavis_ole_test.exe`（[ole_test.cpp](../scidavis/src/ole_test.cpp)、[ole_test_common.h](../scidavis/src/ole_test_common.h)、[scidavis/CMakeLists.txt](../scidavis/CMakeLists.txt)）は 74 の翻訳単位に分割されている。1 つの機能スイートを編集しても該当 `.cpp` ファイルだけの再コンパイルでテストバイナリを更新できる。

### 3.1 スイートの絞り込み実行

```powershell
# 登録済みモジュラースイート一覧を確認（現在 36..139, 141..148 の 111 モジュラー + 1..35 インライン = 計 146 スイート）
.\build\scidavis\scidavis_ole_test.exe --list-suites

# 特定スイートのみ実行
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 78
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 128,144,146

# インラインスイート（1..35）のみ実行
.\build\scidavis\scidavis_ole_test.exe --legacy-only
```

### 3.2 スイート間の設定隔離とデバッグ用一時ファイル保全

- **設定の自動ロールバック**: 一時 INI（`TORIGRAPH_SETTINGS_INI`、`%TEMP%\torigraph_ole_test_settings_<pid>.ini`）は 1 回の実行につき 1 つで、`SuiteSettingsBaseline` がモジュラースイート（36 以降）の前後でその中身を基準の状態に戻す。これによりスイート間で前回のグラフ設定（`2DPlots/LastGraphSettings` 等）が漏れない。インラインスイート 1..35 の間では個別に戻さない。意図的に設定を引き継ぐ挙動を確認したい場合は `TORIGRAPH_TEST_NO_SETTINGS_ISOLATION=1` を設定する。
- **失敗時の成果物保持**: テストが失敗したとき、または環境変数 `TORIGRAPH_TEST_KEEP_TEMP=1` を設定したときは、一時フォルダ（`%TEMP%\torigraph_ole_test_*`）が削除されずにログへ出力される。生成された `.opju`、`.tgp`、`.pptx`、`.png` をそのまま開いて原因を確認できる。
- **非対話ガード**: 実行全体で働くのは `ModalWatchdog`（[ole_test_common.h](../scidavis/src/ole_test_common.h)）で、20 秒放置されたモーダルダイアログを閉じ、その実行を失敗にする。`torigraph_automated_test` プロパティは実行全体に立ち、初回ガイドを抑止する。`torigraph_noninteractive` は確認ダイアログを出さないための値で、必要なスイートが自分の中だけで一時的に立てる。

### 3.3 クリップボード排他つき並列実行（作業キュー）

`scripts/dev.ps1 test -Parallel`（既定 `-Jobs 8`）では、Win32 クリップボードを共有するスイート群（インライン `1..35` およびモジュラー `47, 48, 51, 56, 59, 60, 61, 68, 71, 73, 75, 78, 117, 120, 137, 150, 165, 179`）は 1 本の直列レーン（インラインとモジュラーの 2 プロセス）で順に走らせ、残りの独立スイートは 1 つずつ別プロセスの作業キューに入れて、空いた枠（`-Jobs` から直列レーンの 1 を引いた数）が次の 1 つを取る。前回の所要時間を `<ビルドディレクトリ>/ole_suite_times.txt` に残し、長いスイートから先に始めるので、短いスイートが長いスイートの後ろで待たない。失敗時は該当スイートの標準出力・標準エラーのみが表示され、最後に `[SUMMARY] Failed suites` で番号が並ぶ。

この直列化は 1 回の `-Parallel` 実行の中だけの排他である。別の作業ツリーや別の `test -Suite` と同時に走らせた場合に備え、`scidavis_ole_test.exe` 自身もクリップボードを使うスイートの実行中だけ PC 全体の名前付きミューテックス（`ClipboardSuiteLock`）を取る。対象一覧は [ole_test.cpp](../scidavis/src/ole_test.cpp) の `kClipboardSuites[]` で、`dev.ps1` の `$serialClipboardSet` と同じに保つ（片方だけ変えない）。待ち時間の上限は `TORIGRAPH_TEST_CLIPBOARD_LOCK_TIMEOUT_S`（既定 900 秒）、`TORIGRAPH_TEST_NO_CLIPBOARD_LOCK=1` で排他を外せる。

---

## 4. 実ウィンドウのライブ GUI デバッグ（MCP / JSON-RPC）

外観の崩れ、QSS 適用漏れ、文字見切れ、フォーカス挙動などは、C++ テストを書く前に起動中の `ToriGraph.exe` へ JSON-RPC 2.0 経由で直接命令を送ってその場で確かめるのが最も速い。

### 4.1 `torigraph-dev` MCP（Qt 内部木ベース・第一選択）

MCP サーバーの本体はリポジトリ外の `D:\agy\mcp-servers\torigraph-dev\`（`server.py` と `hidden_desktop.py`、git 管理外）にある。開発ビルドの探索順は `exe_path` 引数 → カレントの `build\scidavis\ToriGraph.exe` → `D:\agy\ToriGraph\build\scidavis\ToriGraph.exe` → 環境変数 `TORIGRAPH_EXE`。`TORIGRAPH_EXE` はこの PC ではインストール版を指しているので、開発版より後に回している（2026-12-13 まではこれが先で、GUI チェックがインストール版を調べていた）。

`torigraph_launch` の `display` で、窓の出し方を選ぶ（2026-12-13 から既定は `hidden`）。

| `display` | 画面に出るか | 中身 |
|---|---|---|
| `hidden`（既定） | 出ない | Windows の見えない別デスクトップ `WinSta0\ToriGraphQA` で、通常の GUI モードとして起動する。メニュー・ドック・ダイアログは普段どおりに作られ、`gui.screenshot` で撮れる |
| `headless` | 出ない | `--headless`。ダイアログを出さず、オブジェクトマネージャなど一部の GUI を作らないので、外観の確認には向かない |
| `visible` | 出る | ユーザーの画面に出す。`windows-uia`、実際のマウス操作、OS のネイティブダイアログの確認にだけ使う |

Qt の `offscreen` 描画（`QT_QPA_PLATFORM=offscreen`）も試したが、Windows 版 Qt5 ではフォントが読み込まれず、文字が一切描かれないので使えない。

C++ 側実装は [PythonAutomationServer_GuiReplay.cpp](../libscidavis/src/PythonAutomationServer_GuiReplay.cpp) と `GuiEventRecorder` にあり、1 操作あたり数十〜百ミリ秒程度で結果が返る。

1. **起動と環境分離**: `torigraph_launch(width=1280, height=860, language="ja", isolated_ini=True)` で、見えないデスクトップに起動する。既定で `TORIGRAPH_NO_OLE_REGISTER=1`、`QT_OPENGL=software`、一時 INI、および（呼び出し側の環境に無ければ）`QT_FONT_DPI=96` が注入される。窓サイズの指定が効かなかったときは戻り値に `warning` が付く。
2. **データ投入**: `torigraph_rpc` から `table.create`・`plot.xy`・`app.open_sample` 等を呼び出し、手操作なしで再現状態を即座に作る。
3. **ウィジェット探索・操作**: `torigraph_gui_tree`（`gui.tree`）で可視ウィジェットの `objectName`・クラス・矩形 `rect`・`target` 記述子を取得し、`torigraph_gui_click`（`gui.click`）や `torigraph_gui_key`（`gui.key`）で操作する。部分座標をクリックする際は `x`, `y` パラメータを個別に渡す。
4. **レイアウト数値検査と目視確認**: `torigraph_gui_layout_lint`（`gui.layout_lint`）でグラフページの文字重なり・枠外はみ出しを定量検査し、`torigraph_gui_screenshot`（`gui.screenshot`）でメイン窓・アクティブ窓・特定 `objectName` ウィジェットを PNG 保存して目視確認する。
5. **記録再生**: `GuiEventRecorder` の操作記録 JSON を `torigraph_gui_replay`（`gui.replay`）でウェイトなし（`speed=0.0`）再生できる。

UI 実装時は主要なボタン・タブ・入力欄・ダイアログに一意な `setObjectName(...)` と `setAccessibleName(...)` を付与しておくことで、日英の文言変更に左右されない高速なセレクタ参照と Windows UI Automation 参照が可能になる。

### 4.2 `windows-uia` MCP（OS 実マウス・ネイティブダイアログ補完）

OS のファイル保存ダイアログ、ウィンドウ枠外のポップアップメニュー位置、実マウスによるホバーやドラッグなど Qt 内部木だけで追跡しづらい現象は、`windows-uia` MCP（`uia_list_windows` → `uia_tree` → `uia_click` / `uia_drag` / `uia_type_keys` → `uia_screenshot`）で補完する。他アプリへの誤爆を防ぐため、入力系ツールはすべて `pid` または `hwnd` の指定を必須としている。ただしそのプロセスが `ToriGraph.exe` であるかまではサーバー側で確かめないので、`uia_list_windows` で得た ToriGraph の値を渡すこと。ライブ構造の確認には `FlaUInspect.exe` も利用できる。

---

## 5. メモリ安全性・起動確認・クラッシュダンプ解析

### 5.1 起動・終了スモークテスト（`dev.ps1 smoke`）

`scidavis_ole_test.exe` は [main.cpp](../scidavis/src/main.cpp) を経由しないため、アプリケーション起動時の初期化や終了時クリーンアップでのクラッシュは [test_app_launch_smoke.py](../python/tests/test_app_launch_smoke.py) で早期検出する。ヘッドレス起動・可視ウィンドウ起動・Python SDK `tg.launch` の 3 パターンと、クラッシュダンプの自己診断 4 件（下記 5.3）が約 12 秒で完了し、`dev.ps1 gate` および `gate-parallel` では全件テストの前に実行して早期失敗させる構成になっている。

### 5.2 MSVC AddressSanitizer 検証（`dev.ps1 asan`）

ポインタ寿命、ダイアログ破棄順、Undo/Redo、ヒープ破壊の調査には、通常ビルドと分離された `build-asan/` を使う。

```powershell
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 asan -Suite 136,137,138,139
```

`CMakeLists.txt` の `TORIGRAPH_SANITIZE_ADDRESS=ON` オプションにより `/fsanitize=address /Z7 /bigobj` でビルドされ、`ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:allocator_may_return_null=1` で対象スイートだけを即時に検証できる。

### 5.3 MiniDump ＋ 分離 PDB 自動トリアージ

実行中の `ToriGraph.exe` がクラッシュすると、[CrashHandler.cpp](../libscidavis/src/CrashHandler.cpp) が `%LOCALAPPDATA%\ToriGraph\ToriGraph\CrashDumps\`（`QStandardPaths::AppLocalDataLocation` で、組織名とアプリ名がどちらも ToriGraph のため 2 段になる。`TORIGRAPH_CRASH_DUMP_DIR` 指定時はそのフォルダ）に `ToriGraph-<バージョン>-<UTC 日時>-pid<N>.dmp` という名前でミニダンプを保存する（起動時に古いものを消して 10 個までに減らすので、落ちた直後は 11 個になりうる）。未処理の SEH 例外（スタックオーバーフローを含む。メインスレッドにはダンプを書く分のスタックを 64 KB 確保してある）に加え、`abort()`（`qFatal`・`std::terminate`）、CRT の不正パラメータ、純粋仮想関数呼び出しでもダンプを書く。`TORIGRAPH_DISABLE_CRASH_DUMP` に 0 以外の整数（例 `1`）を設定すると無効化される（`true` のような整数でない値は 0 扱いで無効化されない）。

1 回の落下で書くダンプは 1 つだけで、捕まえていない C++ 例外では CRT がその後に呼ぶ `abort()` のダンプで上書きせず、元の例外（0xE06D7363）を残す。ただし `noexcept` の関数（デストラクタなど）から例外が抜けた場合は MSVC が未処理例外フィルタを通さずに `terminate()` を呼ぶので、残るのは abort のダンプ（0xE0544701）になる。2 つのスレッドがほぼ同時に落ちたときは、後のスレッドが先のダンプの書き終わりを最大 10 秒待つ。

ダンプ経路そのものは、環境変数 `TORIGRAPH_CRASH_SELFTEST` に `seh`（アクセス違反）・`cxx`（捕まえていない C++ 例外）・`abort`・`stack`（スタックオーバーフロー）を設定して `ToriGraph.exe` を起動すると、ハンドラ導入の直後にわざと落として確かめられる（`abort` のダンプの例外コードは 0xE0544701）。`dev.ps1 smoke` が 4 種とも「ダンプが 1 つ・中身あり・例外コードが正しい」ことを検査している。

ハンドラを入れるのは `main.cpp` 経由で起動した `ToriGraph.exe` だけで、`scidavis_ole_test.exe` と ASan ビルド（ASan ランタイム読み込み時）ではダンプを書かない。ASan 版の落下は ASan のレポートで原因を見る。

解析は次のいずれかで行う。

1. **`torigraph-dev` MCP**: `torigraph_crash_triage(pdb_dir="D:/agy/ToriGraph/build/scidavis")` を呼ぶと、`TORIGRAPH_CRASH_DUMP_DIR` と上記の保存先から最新 `.dmp` を選んで `cdb.exe` で `!analyze -v; .ecxr; kp 30; q` を自動実行する。初回はシンボル取得に時間がかかるため上限は既定 600 秒（`timeout` で変更可）。
2. **CLI から直接 `cdb.exe` / `WinDbgX.exe` を起動**:

```powershell
$cdb = (Get-AppxPackage -Name '*WinDbg*' | Select-Object -First 1).InstallLocation + "\amd64\cdb.exe"
$dmp = (Get-ChildItem "$env:LOCALAPPDATA\ToriGraph\ToriGraph\CrashDumps\ToriGraph-*.dmp" | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
$pdb = "D:\agy\ToriGraph\build\scidavis"
& $cdb -z $dmp -y "$pdb;srv*" -c "!analyze -v; .ecxr; kp 30; q"
```

PDB はビルドごとに GUID で実行ファイルと結びつくため、必ず**クラッシュしたバイナリに対応するビルドディレクトリ**（Release なら `build\scidavis`、別作業ツリーや `-BuildDir` で作ったビルドならその `scidavis` フォルダ）をシンボルパスへ指定する。

---

## 6. デバッグ時の安全・再現性条件

高速デバッグと並列テストを安全に回すため、スクリプトおよび MCP サーバーは以下の環境分離を設定している。

| 環境変数・規約 | 目的 |
|---|---|
| `TORIGRAPH_NO_OLE_REGISTER=1` | 開発・テスト実行時にインストール済み `ToriGraph.Graph.1`（`HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}`）を上書きしない。 |
| `TORIGRAPH_SETTINGS_INI=<temp.ini>` | テストや MCP セッションごとに設定ファイルを分離し、ユーザー設定の汚染とスイート間干渉を防ぐ。 |
| `QT_OPENGL=software` / `QT_OPENGL_DLL` | バンドル済み `opengl32sw.dll` を明示指定し、ヘッドレスやバックグラウンド実行時でも 3D/OpenGL コンテキスト生成を安定させる。 |
| `QT_FONT_DPI=96` | ホストのディスプレイ拡大率によるピクセル差を防ぎ、視覚回帰テストとレイアウト検査の再現性を保つ（高 DPI 確認時のみ `144` 等を明示）。`dev.ps1` の `test`・`asan`・`smoke` と `torigraph-dev` MCP の launch が未設定時に入れる。`py-test` では視覚回帰テスト（`test_sample_gallery_visual.py`）が自分で設定する。 |
| PowerPoint / Origin 非干渉 | デバッグや自動テストから既存の `POWERPNT.EXE` や Origin を強制終了せず、OLE `.pptx` 検証には Zero-COM 実装（`PptxExport.cpp` / `torigraph.pptx`）のみを使う。 |

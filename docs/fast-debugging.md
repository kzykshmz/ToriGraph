# 高速デバッグの手引き

ToriGraph の不具合を、全体のビルドや全テストを毎回回さずに調べるための手引きです。開発者向けで、日本語版だけがあります。

[← ドキュメント一覧](README.ja.md) · [Architecture](architecture.md) · [CONTRIBUTING](../CONTRIBUTING.md)

- [1. どこから調べるか](#1-どこから調べるか)
- [2. ビルドを速くする](#2-ビルドを速くする)
- [3. C++ テストを絞って回す](#3-c-テストを絞って回す)
- [4. 動いている画面を調べる](#4-動いている画面を調べる)
- [5. 起動・メモリ・クラッシュ](#5-起動メモリクラッシュ)
- [6. 守ること](#6-守ること)

## 1. どこから調べるか

上の段から順に試します。直したあとの確認だけ、下の段まで進みます。以下の `dev.ps1` は `powershell -ExecutionPolicy Bypass -File scripts/dev.ps1` の略です。

| 調べたいこと | 使うもの | 目安 |
|---|---|---|
| 版の不一致、用語の揺れ、決まりごとの違反、文書のリンク切れ | `dev.ps1 lint` | 十数秒 |
| 1 つの機能の修正 | `dev.ps1 test -Suite <番号>` | ビルドのあと数秒 |
| 起動・終了時に落ちる | `dev.ps1 smoke` | 十数秒 |
| 画面の崩れ、クリックの反応 | `torigraph-dev` MCP（[4 章](#4-動いている画面を調べる)） | 1 操作 0.2 秒以下 |
| 解放後の参照、範囲外の書き込み | `dev.ps1 asan -Suite <番号>` | ビルドのあと数秒 |
| すでに落ちたものの原因 | クラッシュダンプ（[5 章](#5-起動メモリクラッシュ)） | 数分 |
| 全体の確認 | `dev.ps1 test -Parallel`、`dev.ps1 gate-parallel` | 数分 |

## 2. ビルドを速くする

```powershell
# テスト用の実行ファイルだけをビルドする
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build -TestOnly

# ビルドしてから、選んだスイートを実行する（既定）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 138,139

# ビルドせずに実行する
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 138,139
```

- `test` は、実行の前に増分ビルドをします。古い実行ファイルを調べてしまうことはありません。
- 並列で作業するときは、`-BuildDir build-worker1` のように出力先を分けます。
- 同じ `build/` でテストだけを並行して回すときは、必ず `-NoBuild` を付けます。付けないと、実行中のファイルの再リンクが LNK1104 で止まります。
- git worktree に `.deps` や `.tools` がなければ、`dev.ps1` が元のリポジトリのものを使います。

**ヘッダーを直したのに反映されないとき**は、`dev.ps1 configure` で構成し直してから、全部を作り直します。日本語の MSVC では、`sccache` が `/showIncludes` の出力を壊し、依存関係が記録されないことがあります。今の `CMakeLists.txt` は、構成のときに調べて `sccache` を自動で外します。

**デバッグ情報**は、Release でも `build/scidavis/ToriGraph.pdb` と `scidavis_ole_test.pdb` に出ます。`/Z7` を使っているので、並列ビルドで PDB のロックが競合しません。

## 3. C++ テストを絞って回す

```powershell
# 登録済みのスイートを一覧する
.\build\scidavis\scidavis_ole_test.exe --list-suites

# 番号を選んで実行する
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -NoBuild -Suite 128,144

# 1〜35 番（ole_test.cpp の中にあるもの）だけを実行する
.\build\scidavis\scidavis_ole_test.exe --legacy-only
```

### 失敗したとき

- 一時フォルダ `%TEMP%\torigraph_ole_test_*` が残り、場所がログに出ます。作られた `.opju` や `.pptx` を開いて確かめられます。
- 成功しても残したいときは、`TORIGRAPH_TEST_KEEP_TEMP=1` を設定します。
- 20 秒開いたままのダイアログは自動で閉じられ、その実行は失敗になります。

### スイートどうしの影響

- 設定は一時的な INI に書かれ、36 番以降は、スイートごとに元へ戻ります。戻したくないときは `TORIGRAPH_TEST_NO_SETTINGS_ISOLATION=1` を設定します。
- 1〜35 番の間では、設定を戻しません。

### 並列実行とクリップボード

`dev.ps1 test -Parallel` は、スイートを複数のプロセスに分けます（既定は `-Jobs 8`）。クリップボードを使うスイートは、1 つのプロセスで順番に実行します。

対象は `1..35` と `47, 48, 51, 56, 59, 60, 61, 68, 71, 73, 75, 78, 117, 120, 137, 150, 165, 179, 225, 234` です。

クリップボードを使うスイートを追加したら、上の一覧と次の 2 か所に番号を足します。

- `scripts/dev.ps1` の `$serialClipboardSet`
- `scidavis/src/ole_test.cpp` の `kClipboardSuites[]`

後者は、別の作業ツリーのテストと同時に走らせたときの排他に使います。待つ時間の上限は `TORIGRAPH_TEST_CLIPBOARD_LOCK_TIMEOUT_S`（既定 900 秒）で、`TORIGRAPH_TEST_NO_CLIPBOARD_LOCK=1` にすると排他をしません。

## 4. 動いている画面を調べる

### `torigraph-dev` MCP（まず使うもの）

本体は、リポジトリの外の `D:\agy\mcp-servers\torigraph-dev\` にあります。

| 順 | すること | ツール |
|---|---|---|
| 1 | 起動する | `torigraph_launch(width=1280, height=860, language="ja", isolated_ini=True)` |
| 2 | データを入れて、状態を作る | `torigraph_rpc`（`table.create`、`plot.xy` など） |
| 3 | 部品を探して操作する | `torigraph_gui_tree`、`torigraph_gui_click`、`torigraph_gui_key` |
| 4 | 重なり・はみ出しを調べる | `torigraph_gui_layout_lint`、`torigraph_gui_ui_lint` |
| 5 | 目で確かめる | `torigraph_gui_screenshot`、`torigraph_gui_visual_diff` |
| 6 | 終わる | `torigraph_close` |

窓の出し方は `display` で選びます。

| `display` | 画面 | 使いどころ |
|---|---|---|
| `hidden`（既定） | 出ない | ふつうの確認。見えない別のデスクトップで、通常の画面として動く |
| `headless` | 出ない | データだけの確認。ダイアログなど一部の画面は作られない |
| `visible` | 出る | 実際のマウス操作や、OS のダイアログの確認 |

- 調べる実行ファイルは、`exe_path`、カレントの `build\scidavis\`、`D:\agy\ToriGraph\build\scidavis\`、環境変数 `TORIGRAPH_EXE` の順に探します。
- 操作を記録した JSON は、`torigraph_gui_replay` で再生できます。
- Qt の `offscreen` は使えません。Windows では文字が描かれないためです。
- 新しいボタンやダイアログには、一意な `setObjectName(...)` と `setAccessibleName(...)` を付けます。表示言語が変わっても探せます。

### `windows-uia` MCP（補助）

OS のファイルダイアログや、実際のマウスによるドラッグを調べるときに使います。入力の対象には、`uia_list_windows` で得た ToriGraph の `pid` か `hwnd` を必ず指定します。

## 5. 起動・メモリ・クラッシュ

### 起動と終了

`scidavis_ole_test.exe` は `main.cpp` を通りません。起動や終了で落ちる不具合は、`dev.ps1 smoke` でしか見つかりません。

### AddressSanitizer

```powershell
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 asan -Suite 136,137
```

通常のビルドとは別の `build-asan/` に作ります。

### クラッシュダンプ

`ToriGraph.exe` が落ちると、次の場所に `ToriGraph-<版>-<UTC 日時>-pid<番号>.dmp` ができます。起動のときに、新しい 10 個を残して消します。

`%LOCALAPPDATA%\ToriGraph\ToriGraph\CrashDumps\`

解析は、次のどちらかで行います。

**MCP を使う**：`torigraph_crash_triage(pdb_dir="D:/agy/ToriGraph/build/scidavis")`。最新のダンプを選んで `cdb.exe` で調べます。初回はシンボルの取得に時間がかかります。

**自分で `cdb.exe` を動かす**：

```powershell
$cdb = (Get-AppxPackage -Name '*WinDbg*' | Select-Object -First 1).InstallLocation + "\amd64\cdb.exe"
$dmp = (Get-ChildItem "$env:LOCALAPPDATA\ToriGraph\ToriGraph\CrashDumps\ToriGraph-*.dmp" | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
$pdb = "D:\agy\ToriGraph\build\scidavis"
& $cdb -z $dmp -y "$pdb;srv*" -c "!analyze -v; .ecxr; kp 30; q"
```

PDB は、**落ちた実行ファイルと同じビルド**のものを指定します。別のビルドの PDB では、行番号が出ません。

| 例外コード | 意味 |
|---|---|
| `0xE06D7363` | 捕まえていない C++ 例外 |
| `0xE0544701` | `abort()`（`qFatal`、`std::terminate`、`noexcept` の関数から抜けた例外を含む） |

| 環境変数 | 働き |
|---|---|
| `TORIGRAPH_CRASH_DUMP_DIR` | ダンプの保存先を変える |
| `TORIGRAPH_DISABLE_CRASH_DUMP=1` | ダンプを作らない。0 以外の整数で指定する（`true` は効かない） |
| `TORIGRAPH_CRASH_SELFTEST` | わざと落として、ダンプができるか確かめる（`seh`、`cxx`、`abort`、`stack`） |

`scidavis_ole_test.exe` と AddressSanitizer のビルドは、ダンプを作りません。

## 6. 守ること

`dev.ps1` と MCP は、次の値を自動で設定します。ほかの方法で起動するときは、自分で設定してください。

| 設定 | 理由 |
|---|---|
| `TORIGRAPH_NO_OLE_REGISTER=1` | インストール版の PowerPoint 連携の登録を、開発版で上書きしない |
| `TORIGRAPH_SETTINGS_INI=<一時ファイル>` | ふだんの設定を変えない |
| `QT_OPENGL=software` | 画面を出さなくても 3D を描ける |
| `QT_FONT_DPI=96` | 画面の拡大率による違いをなくす |

起動中の PowerPoint や Origin を、テストから終了させてはいけません。

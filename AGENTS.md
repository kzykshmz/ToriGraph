# ToriGraph エージェント開発規約 (`AGENTS.md`)

このリポジトリ（`d:\agy\ToriGraph`）で作業するすべての AI エージェント・サブエージェントは、以下の手順と安全条件に従うこと。

## 1. アーキテクチャ概要と単一情報源

- **C++ / Qt5 コア**: `libscidavis/`（静的ライブラリ）＋ `scidavis/`（実行ファイル `ToriGraph.exe` および自動回帰テスト `scidavis_ole_test.exe`）＋ `fitPlugins/`（GSL フィットプラグイン群）。
- **Python JSON-RPC 2.0 SDK**: `python/torigraph/`（標準ライブラリのみで動作するクライアント `client.py` と Zero-COM ネイティブ OLE スライド生成 `pptx.py`）。
- **バージョンの単一情報源**: ルート `CMakeLists.txt` の `project(scidavis VERSION x.y.z)` と `TORIGRAPH_RELEASE_DATE` が唯一の正本。変更時は `python/torigraph/__init__.py` の `__version__` も同時に更新し、`python scripts/check_version.py` で検証する。
- **日本語翻訳辞書**: `libscidavis/src/I18nJapanese.cpp` および `libscidavis/src/i18n/`。変更後は必ず `python scripts/check_ja_glossary.py` を通す。

## 2. 標準ビルド・テスト・解析コマンド（`scripts/dev.ps1`）

日本語 Windows での MSVC `/showIncludes` 文字化け防止（`VSLANG=1033`）、`sccache`、PCH、`.deps` の Qt ランタイムパス通しはすべて `scripts/dev.ps1` に集約されている。素の `cmake` を手打ちするより `scripts/dev.ps1` を優先する。

```powershell
# 1. CMake 構成＋インクリメンタルビルド（Release + PCH + sccache + 分離 PDB）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build

# 2. C++ 個別スイート高速実行（Suites 36..139・141..221 は任意の番号をカンマ区切りで指定可、54・140 は欠番）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 78
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 40,77,78

# 3. C++ 全スイート一括回帰実行（Suites 1..221、54・140 欠番・計 219 スイート）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Parallel

# 4. MSVC AddressSanitizer（Use-After-Free / ヒープ破壊検査、build-asan/ に分離ビルド）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 asan -Suite 78

# 5. Python SDK 並列テスト（pytest-xdist + Hypothesis + 視覚回帰テスト）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 py-test

# 5b. 実アプリ（ToriGraph.exe）の起動煙テスト（約10秒。gate / gate-parallel にも組み込み済み）
#     scidavis_ole_test.exe は本体の起動処理を通らないので、起動時の落下はこれでしか見つからない
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 smoke

# 6. バージョン整合・日本語用語集・静的衛生検査 (check_static_hygiene.py)・Ruff リンター一括チェック
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 lint

# 7. 統合検証ゲート（lint + build + test + py-test / ASan 並列重複実行）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 gate
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 gate-parallel

# 8. C++ 静的解析 / フォーマット / キャッシュ / 安全検索
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 format
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 cppcheck -Files libscidavis/src/Foo.cpp
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 tidy -Files libscidavis/src/Foo.cpp
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 cache-stats
python scripts/search_code.py "パターン" libscidavis python
```

## 3. 厳守すべき安全条件・並列作業ルール

1. **OLE レジストリ汚染の禁止**:
   - 開発・テスト実行時は必ず `TORIGRAPH_NO_OLE_REGISTER=1` を維持する（`scripts/dev.ps1` と `CMakePresets.json` では自動設定済み）。ユーザー環境にインストール済みの `ToriGraph.Graph.1`（`HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}`）を開発ビルドで勝手に上書きしてはならない。
2. **並列サブエージェントでのビルドディレクトリ分離**:
   - 複数のサブエージェントやワークツリーで同時にコンパイルする場合、共有の `build/` を奪い合わないよう `-BuildDir build-worker1` のように専用の出力先を指定する（PCH と並列ビルドで、新しいディレクトリでも 2 分前後で終わる）。
   - `dev.ps1 test` は実行前に `scidavis_ole_test` を増分ビルドする（古いバイナリを検査しないため）。同じ `build/` を共有したままテストだけを並行で回すときは `-NoBuild` を付ける（付けないと実行中の exe の再リンクが LNK1104 で止まる）。
   - 日本語の MSVC では sccache がインクルード行（`/showIncludes`）を壊し、ninja がヘッダーの依存を記録できない（ヘッダーを変えてもオブジェクトが作り直されず、`ToriGraph.exe` が起動時に落ちた）。このためルート `CMakeLists.txt` が構成時に sccache を試し、出力が `cl` と違えば外す。2026-12-07 より前に構成したビルドディレクトリは、`dev.ps1 configure` で構成し直してから全部作り直す。
3. **PowerPoint / クリップボード安全条件**:
   - 自動テストや SDK から既存の `POWERPNT.EXE` や Origin インスタンスを強制終了しない。OLE `.pptx` 出力は Zero-COM（`torigraph.pptx` / `PptxExport.cpp`）を使う。
4. **テスト追加場所**:
   - `scidavis/src/ole_test.cpp` は `ole_test_common.h` と 148 の翻訳単位（`ole_test.cpp`、グループ化ファイル `ole_test_suites_36_46.cpp` 〜 `ole_test_suites_73_78.cpp`、および個別ファイル `ole_test_suites_79.cpp` 〜 `ole_test_suites_221.cpp`）に分割されており、Suites `1..35`（インライン）＋ Suites `36..139`・`141..221`（`54` と `140` は欠番、184 モジュラースイート、計 219 スイート）で構成されている。新規 C++ 回帰スイートを追加する際は 1 ファイルを肥大化させず、新しいスイートファイル（例: `ole_test_suites_222.cpp`。番号は `scidavis_ole_test.exe --list-suites` で空きを確かめる）に追加して `ole_test_common.h`、`kModularSuites[]`、および `scidavis/CMakeLists.txt`（`OLE_TEST_SRCS` と CTest の `_ole_suite_ids` の一覧）に登録する。
5. **実ウィンドウ GUI QA・クラッシュ解析ワークフロー（`torigraph-gui-qa` / `torigraph-crash-triage`）**:
   - 実アプリ画面の目視・レイアウト・UI クリップ検証には `torigraph-dev` MCP（`torigraph_launch` → `torigraph_gui_tree` / `torigraph_gui_click` / `torigraph_gui_key` / `torigraph_gui_screenshot` / `torigraph_gui_layout_lint` / `torigraph_gui_ui_lint` / `torigraph_gui_visual_diff` → `torigraph_close`）と `torigraph-gui-qa` スキルを第一選択とし、OS レベル操作やネイティブダイアログには `pid` / `hwnd` 指定必須で `windows-uia` MCP を補完利用する。
   - GUI チェックは、できるだけユーザーの画面に窓を出さずに行う。`torigraph_launch` の既定 `display="hidden"` は見えない別デスクトップで通常の GUI として起動するので、まずこれを使う。`display="visible"` で画面に出すのは、`windows-uia`・実際のマウス操作・OS のネイティブダイアログの確認が要るときだけにする。
   - クラッシュ時は `torigraph_crash_triage`（`.tools/bin/cdb.cmd` 経由の `cdb.exe`）または `torigraph-crash-triage` スキルで `.dmp` と対応ビルドの分離 `.pdb` を突き合わせて原因を特定する。
   - 静的衛生検査 (`scripts/check_static_hygiene.py`) は `deleteLater()` 前の `blockSignals(true)` / 引数なし `disconnect()` 禁止（Qt5 `QStyleSheetStyleCaches` 保護）および汎用単語へのコンテキストなし `registerExtraTranslation()` 禁止も検査する。
   - 新規または修正した主要ウィジェット（ボタン・タブ・入力欄・ダイアログ）には一意な `setObjectName(...)` と分かりやすい `setAccessibleName(...)` を付与する。
6. **Git 運用と通知**:
   - 作業前後で `git status` と `origin/main` との競合有無を確認する。
   - **`git push` はユーザーから明示的に頼まれたときだけ行う。**
   - 完了時のスマホ通知を頼まれている場合は `powershell -ExecutionPolicy Bypass -File scripts/notify-phone.ps1 -Title "ToriGraph" -Message "..."` を実行する（Slack は本人名義投稿で通知が鳴らないため通知手段に使わない）。

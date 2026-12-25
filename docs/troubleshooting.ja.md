# トラブルシューティング & FAQ (v1.1.0)

[English](troubleshooting.md) | **日本語**

[← ドキュメント一覧](README.md) · [はじめてガイド](getting-started.ja.md) · [PowerPoint OLE](powerpoint-ole.ja.md) · [プロジェクト移行](origin-migration.ja.md)

**ToriGraph 1.1.0（`GUI 1.0.0`）** で遭遇しやすい症状から該当セクションへすぐ移動できます。

| 症状 | 主な原因 | 参照先 |
|---|---|---|
| インストール・起動時に「Windows によって PC が保護されました」と出る | 未署名バイナリに対する SmartScreen 警告 | [§1 SmartScreen・自動アップデート・SHA-256 検証](#1-smartscreen自動アップデートsha-256-検証) |
| 自動アップデータが GitHub ページを開き手動更新になる | チェックサム欠落、署名必須ポリシー、またはプロキシ制限 | [§1 SmartScreen・自動アップデート・SHA-256 検証](#1-smartscreen自動アップデートsha-256-検証) |
| PowerPoint 上のグラフをダブルクリックしても開かない / 別バージョンが開く | `HKCU` / `HKLM` OLE 登録の欠落または競合 | [§2 PowerPoint OLE と `.pptx` のエラー](#2-powerpoint-ole-と-pptx-のエラー) |
| `to_pptx()` がテンプレートを拒否する / 静的画像に変わる | Strict OOXML 形式または 128 MB / 256 MB OLE 上限 | [§2 PowerPoint OLE と `.pptx` のエラー](#2-powerpoint-ole-と-pptx-のエラー) |
| Python `tg.launch()` が `ToriGraph.exe` を見つけられない / 警告が出る | `TORIGRAPH_EXE` 未設定または SDK バージョン不一致 | [§3 Python SDK 検出とバージョン警告](#3-python-sdk-検出とバージョン警告) |
| CSV や `.opju` の日本語・CJK 文字が文字化けする | 文字コード不一致（Shift-JIS / CP932 / GBK / UTF-8） | [§4 文字コード・CSV・`.opju` の文字化け](#4-文字コードcsvopju-の文字化け) |
| `.xls` が開けない / 貼付データが 1 列に入る / `"BelowDL"` 混在 | 旧 `.xls` 非対応、タブ以外の区切り文字、混在テキスト仕様 | [§5 Excel 取込・貼り付け・混在テキスト](#5-excel-取込貼り付け混在テキスト) |
| HiDPI 環境で文字が大小不揃い、または 3D グラフが真っ白・崩れる | GPU OpenGL ドライバ不具合または Windows スケーリング | [§6 HiDPI と OpenGL 3D 描画](#6-hidpi-と-opengl-3d-描画) |
| ホイールでズームせずスクロールする、`Ctrl+J` vs `Ctrl+Shift+O`、EPS が PDF になる | `GUI 1.0.0` 操作仕様、Qt5 EPS 廃止、クラウド同期ロック | [§7 UI モード・ショートカット・作図・保存](#7-ui-モードショートカット作図保存) |
| `log()` の底、日時の `0.375` 日差、`1.0.0` 既定スタイルの違い | `1.0.0` 移行仕様（`FormulaLogBase=10`・論文既定体裁） | [§8 `1.0.0` 移行と数値挙動の注意点](#8-100-移行と数値挙動の注意点) |

---

## 1. SmartScreen・自動アップデート・SHA-256 検証

### 「Windows によって PC が保護されました」（SmartScreen）が表示される
- **原因:** 現在配布中の ToriGraph バイナリは有料 Authenticode 証明書で署名されていないため、初回ダウンロード・実行時に SmartScreen の確認画面が表示されます。
- **対処:** 公式 [GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest) から入手したファイルであることを確認し、同ページの `SHA256SUMS.txt` と SHA-256 ハッシュ（PowerShell 例：`Get-FileHash ToriGraph-1.1.0-win64-setup.exe -Algorithm SHA256`）を照合した上で、**「詳細情報」→「実行」** をクリックしてください。出所不明のファイルでは絶対に回避しないでください。

### 自動アップデータが GitHub ページを開く / 手動更新にフォールバックする
- **仕組み:** **「ヘルプ」→「アップデートを確認…」**（および **「環境設定」→「オプション」→「全般」→「アップデート」**）は許可リストで検証された GitHub Releases API へ HTTPS（Windows WinINET / PAC プロキシ対応）で問い合わせます。起動時の自動チェックは 24 時間に 1 回へ自動的にスロットリングされます。
- **必須の SHA-256 検証:** リリースの `digest` フィールドまたは同梱の **`SHA256SUMS.txt`** / `.sha256` アセットから期待ハッシュを自動取得し、ダウンロード後のパッケージを SHA-256 検証した上で PowerShell 置換スクリプトをステージングします。
- **手動ダウンロードへフォールバックする場合:**
  1. 対象リリースに SHA-256 チェックサムが公開されていない場合（既定 `AutoUpdate/AllowUnverifiedInstall=false`）、または管理者が `AutoUpdate/RequireCodeSignature=true` を有効にしている場合は、安全のため自動差し替えを行わず GitHub Releases ページを案内します。
  2. 認証プロキシ等で API 通信が遮断されている場合は、ブラウザからインストーラーと `SHA256SUMS.txt` を直接ダウンロードしてハッシュ確認後に実行してください。

---

## 2. PowerPoint OLE と `.pptx` のエラー

### PowerPoint 上の埋め込みグラフをダブルクリックしても ToriGraph が開かない
- **原因:**
  1. レジストリ登録を行っていない **ポータブル ZIP 版** を使用している。
  2. `TORIGRAPH_NO_OLE_REGISTER=1` なしで起動した開発ビルドが `HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}` を上書きした。
  3. 古い全ユーザー向け (`HKLM`) 登録とユーザー単位 (`HKCU`) キーが競合している、または登録先 `ToriGraph.exe` の隣に `Qt5Core.dll` がない。
- **対処:**
  1. ToriGraph の **「ヘルプ」→「PowerPoint 連携 (OLE 登録) を修復…」**（またはスタートメニューの **ToriGraph → Re-register OLE Server**）を実行します。
  2. PowerPoint を完全に終了してから再度開き、グラフをダブルクリックします。
  3. PowerShell スクリプトで直接確認・修復することも可能です：
     ```powershell
     powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect
     powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install
     ```
  4. `Inspect` で古い `HKLM` 登録が残っている場合は Windows の「設定」から旧版をアンインストールしてください（管理者権限が必要）。開発・テスト実行時は必ず `TORIGRAPH_NO_OLE_REGISTER=1` を維持してください。

### `to_pptx()` が `Strict OOXML` エラーを出す
- **原因:** テンプレート `.pptx` が *Strict Open XML プレゼンテーション* 形式で保存されています（`python-pptx` / ToriGraph 非対応）。
- **対処:** PowerPoint でテンプレートを開き、**「ファイル」→「名前を付けて保存」** から標準の **PowerPoint プレゼンテーション (`.pptx`)** として保存し直してください。

### 埋め込みグラフが静的画像に変わった（または `GraphOnly` に縮小された）
- **原因:** PowerPoint の OLE2 制限（単一ストリーム 128 MB 上限、複合ファイル合計 256 MB 未満）を超えました。
- **対処:** `embed_scope="graph"`（既定）のままにするか、埋め込み前に不要な巨大データ列を削除してください。

---

## 3. Python SDK 検出とバージョン警告

### `tg.launch()` が `ToriGraph.exe` を見つけられない
`_discover_torigraph_executable()` は次の優先順位で検索します：
1. `tg.launch(exe_path=...)` / `connect_or_launch(exe_path=...)` の明示引数
2. 環境変数 `TORIGRAPH_EXE`
3. リポジトリ内ビルドフォルダ（`build/scidavis/Release/ToriGraph.exe` 等）
4. `PATH` 上の実行ファイル（`ToriGraph.exe`, `ToriGraph`, `scidavis.exe`, `scidavis`）
5. Windows レジストリ（`HKCU` → `HKLM` の `LocalServer32\ServerExecutable`）
6. 標準インストール先（`%LOCALAPPDATA%\Programs\ToriGraph\ToriGraph.exe`, `%ProgramFiles%\ToriGraph\ToriGraph.exe`）

- **対処:** 環境変数 `TORIGRAPH_EXE` に `ToriGraph.exe` のフルパスを設定するか、`exe_path=...` を渡してください。

### 接続時に `ToriGraphVersionWarning` が出る
- **原因:** インストール済みの Python `torigraph` パッケージと起動中の `ToriGraph.exe` のバージョンが一致していません（例：`1.1.0` と古い wheel）。
- **対処:** 本体と同バージョンの wheel を再インストールする（`scripts/install-python-sdk.ps1` または `pip install -e ./python`）か、意図的に許容する場合は `check_version=False` を指定してください。

---

## 4. 文字コード・CSV・`.opju` の文字化け

### CSV / TSV / TXT の日本語が文字化けする
- **原因:** 自動判定は **UTF-8**・**UTF-16**・**Shift-JIS（CP932）** に対応していますが、短いファイルや特殊な文字コードでは誤判定されることがあります。
- **対処:** ファイルを **UTF-8** で保存し直すか、ASCII インポートダイアログで文字コードを明示指定してください。

### `.opju` プロジェクトの読込後に文字が化ける
- **原因:** 旧 CPYUA 形式の `.opju` は UTF-16/UTF-8 ではなく Windows コードページで 8-bit 文字列を保持しています。`ImportOPJU` は UTF-8・Shift-JIS (CP932)・Windows-1252・GBK・EUC-KR・Big5 を自動判定しますが、極端に短い文字列では誤認する場合があります。
- **対処:** 可能であれば Unicode 版 ZIP `.opju` として保存し直すか、`ImportOPJU::importFile(..., codePage)` でコードページ（日本語は `932`）を指定してください。

### 日本語の字形が BIZ UDPGothic にならない（BIZ UDPGothic が入っていない PC）
- **既定:** 日本語 UI の文字は、欧文を Arial、かな・漢字を **BIZ UDPGothic** で描きます。グラフ中の日本語（軸題・凡例など）も、Arial や Times New Roman の代替として BIZ UDPGothic を使います。日本語版 Windows 10/11 には BIZ UDPGothic が標準で入っています。
- **BIZ UDPGothic が無い PC での動き:** 起動時に見つからなければ、UI もグラフも Arial のままにし、かな・漢字は Windows の代替フォント（通常は Yu Gothic UI）で描きます。機能はすべて使えますが、次の 3 点が変わります。
  - 和文と欧文で字形が混ざり、文字幅が少し変わるため、ボタンや軸題の収まりが BIZ UDPGothic の PC と同じにはなりません。
  - PDF に書き出した日本語の「日」「力」が康熙部首の文字（U+2F47 / U+2F12）として記録され、PDF 内の文字検索で見つからないことがあります（Yu Gothic UI の対応表によるもの）。
  - 文字の見た目が違うので、論文用の図は BIZ UDPGothic を入れた PC で書き出すのが確実です。
- **対処（入れられる場合）:** Windows の「設定 → 時刻と言語 → 言語と地域 → 日本語 → 言語のオプション」で **日本語補助フォント** を追加するか、SIL Open Font License で配布されている BIZ UDPGothic（Google Fonts `ofl/bizudpgothic`）をインストールし、ToriGraph を起動し直してください。
- **対処（入れられない場合）:** そのまま使えます。字形をそろえたいときは「環境設定」→「オプション」で UI・ワークシートの書体を、グラフは軸題・凡例の書体を、入っている日本語フォント（Yu Gothic UI、Meiryo UI など）に明示して選んでください。利用者が選んだ書体は ToriGraph が書き換えません。
- **開発・検証用:** 環境変数 `TORIGRAPH_NO_JA_UI_FONT=1` を設定して起動すると、BIZ UDPGothic が入っている PC でも「無い PC」と同じ動きになります。GitHub Actions の Windows ランナーには BIZ UDPGothic が無いため、CI は `scripts/ci-install-biz-udpgothic.ps1` で google/fonts の固定コミットから入れてからテストします（入らなければジョブを失敗させます）。

---

## 5. Excel 取込・貼り付け・混在テキスト

### `.xls` やパスワード付き Excel ファイルが開けない
- **原因:** 内蔵インポータは **`.xlsx`** と **`.xlsm`** のみ対応しています（旧バイナリ `.xls` および暗号化ブックは非対応）。
- **対処:** Excel または LibreOffice Calc で開き、パスワード保護を解除して **`.xlsx`** 形式で保存してください。

### 貼り付けたデータが 1 列にまとまってしまう
- **原因:** クリップボード貼り付けは **タブ区切り**（Excel 標準コピー形式）を前提としています。カンマ区切り・スペース区切りのテキストはそのまま 1 列に入ります。
- **対処:** `.csv` として保存し **「ファイル」→「インポート」**（`GUI 1.0.0` は `Ctrl+K`）またはドラッグ＆ドロップで読み込んでください。

### 数値列に `"BelowDL"` や `"ND"` を入力したとき
- **`1.0.0` の仕様:** すでに数値が入っている数値列の一部のセルへ文字列を入力・貼り付けしても、列全体は `Numeric` 型のまま保たれ、セル単位で混在テキスト（`_tg_mixed_texts`）として保存されます。ソート・行追加/削除・Undo/Redo・`.sciprj` 保存でも保持され、作図やフィッティング時は欠損値と同様に自動でスキップされます。

---

## 6. HiDPI と OpenGL 3D 描画

### 文字サイズの不揃いや、3D グラフが真っ白・崩れる現象
- **原因:** マルチモニタの異なる DPI スケーリング、または GPU の OpenGL ドライバ相性問題。
- **対処:** 起動前に以下の環境変数を設定してください：
  ```powershell
  # ソフトウェア OpenGL を強制（VM / リモートデスクトップ / 不安定な GPU ドライバ向け）
  $env:QT_OPENGL = "software"

  # スケーリングズレを防ぐため Qt の論理 DPI を 96 に固定
  $env:QT_FONT_DPI = "96"
  ```

---

## 7. UI モード・ショートカット・作図・保存

### マウスホイールでズームせずページがスクロールする
- **原因:** 既定の **`GUI 1.0.0`** では、キャンバス上の通常ホイールは縦スクロール、`Shift+ホイール` は横スクロールに割り当てられています。
- **対処:** 軸をズームしたい場合は **`Ctrl+ホイール`** を使用してください（`Ctrl+M` / `Ctrl+I` でページズーム、`Ctrl+W` でページ全体表示）。

### `Ctrl+Shift+O` を押すと「PowerPoint 用にコピー」ではなくカラーマネージャが開く
- **原因:** **`GUI 1.0.0`** では **PowerPoint 用にコピー (編集可能)** はグラフ表示時の **`Ctrl+J`** に割り当てられており、`Ctrl+Shift+O` はカラーマネージャ、`Ctrl+Alt+O` は静止画像コピーです（リボン UI 時は `Ctrl+Shift+O`）。
- **対処:** **「編集」→「PowerPoint 用にコピー (編集可能)」**、**グラフ** ツールバーのアイコン、または `GUI 1.0.0` のグラフ上で `Ctrl+J` を使ってください。

### ズームやデータ読取モードから戻れない
- **対処:** `Esc` キー、**`2`** キー（`GUI 1.0.0` のポインタ）、または下部ステータスバーのモード表示をクリックしてください。

### プロットボタンを押しても何も起きない
- **原因:** 列に **X** や **Y** の役割が設定されていないか、ワークシートが空です。
- **対処:** 列ヘッダー右クリック → **「列の役割を設定」→ X / Y** を指定してから再実行してください。

### EPS / PostScript を選んだのに PDF が保存される
- **原因:** **Qt 5 ビルドでは EPS / PostScript 出力は意図的に廃止されています。**
- **対処:** ロスレスのベクター出力には **PDF**・**SVG**・**EMF**（Windows）をご利用ください。

### OneDrive / Dropbox フォルダへの保存が失敗する
- **原因:** クラウド同期クライアントがアップロード中に `.sciprj` ファイルを一時ロックすることがあります。
- **対処:** 数秒待って再試行するか、ローカルフォルダへ **「名前を付けてプロジェクトを保存…」** してください。

### 設定の初期化と研究室共通既定値
- **対処:** **「編集」→「設定を初期化…」** を実行して **ToriGraph を再起動** してください（`.sciprj` プロジェクトやデータは消えません）。`ToriGraph.exe` と同じフォルダに `torigraph-lab-defaults.ini` を置くと、「ユーザー設定 > 研究室既定 > 組み込み既定」の優先順位で未設定項目が補われます。

---

## 8. `1.0.0` 移行と数値挙動の注意点

1. **既定の UI スタイル（`GUI 1.0.0`）:**
   - 初回起動時は **`GUI 1.0.0`**（クラシックメニュー＋四辺ツールバー＋左サイドレール）で開きます。**「表示」→「UIスタイル」**、CLI `--ui-style torigraph` / `gui_1_0_0`、または `app.set_ui_style(..., persist=False)`（保存設定を上書きしないプレビュー切替）でいつでも切り替えられます。
2. **`1.0.0` 論文既定の描画スタイル:**
   - 新規 2D グラフは **1 px 四辺枠**、**4 px 主 / 2 px 副の内向き目盛り**、**透明背景**、**非太字 Arial**、**データの最前面描画**、**ページ密着ウィンドウ** が既定です。既存プロジェクトを開いた場合は元の外観が維持されます。
3. **初回 `UserFunctions` `log()` 自動移行（`FormulaLogBase=10`）:**
   - `1.0.0+` では `log(x)` は常用対数（底 10）、`ln(x)` が自然対数です。初回起動時のみ過去の `QSettings` 内 `UserFunctions` の `log(` を `ln(` へ 1 度だけ変換し `FormulaLogBase=10` を記録するため、以降に新規登録した常用対数 `log(` 式はそのまま保持されます。
4. **日時 ↔ 数値変換（JST 環境での `0.375` 日 / 9 時間差）:**
   - タイムゾーンずれのない現地時刻 `1970-01-01 00:00` を `0` 日として変換します（例：`2024-03-01 00:00` → `19783`）。旧バージョン（JST では `19782.625`）で数値化した列を再変換する場合は先に `0.375` を加算してください。
5. **ヒストグラム曲線 X 座標（ビン中央値）:**
   - ヒストグラム曲線のデータ点はビンの左端ではなく **ビン中央** を使用します（棒グラフの見た目・軸範囲は変わらず、ガウスフィット中心位置や `graph.get_info` の X 範囲がビン半幅分だけ右へシフトします）。
6. **ヘッドレス / バッチ実行時は設定を保存しない:**
   - `--headless` や `tg.launch(headless=True)` 実行時は、言語・UI スタイル・最近使ったファイル等のユーザー設定を一切書き換えません。

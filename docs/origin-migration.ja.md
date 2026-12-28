# プロジェクト移行ガイド（`.opju` / `.opj`）

[English](origin-migration.md) | **日本語**

Origin で作った `.opju` / `.opj` ファイルを ToriGraph で開く方法と、操作の対応表です。Origin から乗り換える方、両方を使う方に向けています。

[← ドキュメント一覧](README.ja.md) · [はじめてガイド](getting-started.ja.md) · [設定早見表](cheatsheet.ja.md) · [困ったときは](troubleshooting.ja.md)

## 1. ファイルを開く

`.opju` または `.opj` をウィンドウにドロップするか、**ファイル → インポート → Origin プロジェクト (.opj/.opju) インポート...** を選びます。Origin は不要です。

取り込まれるものは、ファイルの形式によって違います。

| | `.opj` | `.opju` |
|---|---|---|
| ワークシート（数値と文字）、行列 | ○ | ○ |
| 列のロングネーム・単位・コメント・役割（X、Y、誤差） | ○ | ○ |
| フォルダ、ノート | ○ | × |
| 2D グラフ（複数レイヤーも可。曲線の種類、色、線とシンボル、軸の題と範囲、対数軸、グリッド、凡例、注釈） | ○ | × |

- ワークブックのシートは、1 枚ずつ別の表になります（`Book1`、`Book1@2` など）。
- `.opju` からは、列の数式、セルのマスク、複素数、結果ログ、日付と時刻の表示形式、行列の X/Y 範囲も読み込まれません。日付は Origin の日数の値で入ります。取り込まれなかったものは、読み込んだ後のメッセージに出ます。Python では、`app.import_opj` の結果の `skipped_graphs`、`skipped_matrices`、`skipped_datasets`、`warnings` で分かります。
- `.opj` のグラフは、既定のページの大きさに収めます。Origin で重ねてあるレイヤー（左右 2 軸など）は、横に並べて配置されます。文字が重なるときは、ページを大きくするか、スタイルプリセットを適用してください。
- 独自のテンプレート、LabTalk スクリプト、特殊なグラフは、そのままは再現されません。取り込んだ後に見た目を確かめてください。
- 行列の欠損セルは、空のまま取り込まれます。
- 元のファイルは変更されません。作業した結果は ToriGraph の `.sciprj` に保存します。
- 自分でビルドした ToriGraph で `.opj` を読むには、`-DORIGIN_IMPORT=ON` が必要です（配布版は対応済みです）。

文字コードは自動で判定します。文字化けするときは、Python から文字コードを指定して読み込めます。

```python
app.import_opj("old.opj", codec="Shift-JIS")
```

指定した文字コードは、UTF-8 として読めない文字列だけに使われます。名前の綴りを間違えるとエラーになります。

## 2. 操作の対応表

| Origin | ToriGraph での呼び名 | 場所 |
|---|---|---|
| Long Name / Units / Comments | ロングネーム / 単位 / コメント | 列見出しの行をダブルクリック |
| Set Column Values | 列値の設定 | `Ctrl+Q`、または `F(x)=` の行 |
| Set As X / Y / Y Error | 列の役割を設定 | 列見出しを右クリック |
| Plot Details | 作図の詳細 | 曲線をダブルクリック |
| Axis ダイアログ | 軸の設定 | 軸をダブルクリック、またはオブジェクトマネージャの「軸」タブ |
| Object Manager | オブジェクトマネージャ | `Alt+8` |
| Layer Contents | レイヤー内容 | `F12` |
| Merge Graph Windows | グラフウィンドウを結合 | **グラフ** メニュー |
| Theme、Copy / Paste Format | スタイルプリセット、書式のコピー・貼り付け | **書式 → スタイルプリセット**、`Ctrl+Alt+C` / `Ctrl+Alt+V` |
| Graph Template（`.otpu`） | テンプレート（`.qpt`） | **ファイル → テンプレート (.qpt)** |
| Recalculate（緑の錠） | 再計算（自動 / 手動 / 無効） | **解析 → 再計算** |
| Mask | データマスク | **データ → データマスク** |
| Peak Analyzer | ピークアナライザ | **解析 → ピークとベースライン** |
| Nonlinear Curve Fit | 非線形曲線フィット | `Ctrl+Y` |
| Gadgets | ガジェット | **ガジェット** メニュー |
| Screen Reader / Data Reader | スクリーンリーダ / データリーダ | `2` / `3`（`Esc` で終わる） |
| Copy Page | PowerPoint 用にコピー | `Ctrl+J` |

そのほかのキーは [設定早見表のショートカット](cheatsheet.ja.md#12-ショートカット) にあります。

## 3. Origin と違うところ

| 項目 | ToriGraph では |
|---|---|
| 列の式 | `col("Stress") / 1000` のように書きます。別の表は `col("表名/B")` で参照します。LabTalk は使えません |
| 対数 | 列の式の `log(x)` は常用対数、`ln(x)` は自然対数です |
| 数値列の文字 | `ND` などを数値列のセルに入れても、列は数値のままで文字も残ります |
| 日時を数値にした値 | 1970-01-01 00:00 を 0 とする日数です。Origin のユリウス日とは値が違います |
| 自動処理 | LabTalk の代わりに Python を使います。[Python SDK](../python/README.md) をご覧ください |
| スライドへの貼り付け | プリセット `lab_slide_83mm` を使うと、140 % で貼られて 18 pt に揃います。[PowerPoint 連携ガイド](powerpoint-ole.ja.md) をご覧ください |

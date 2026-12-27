# ToriGraph

[English](README.md) | **日本語**

[![CI](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml/badge.svg)](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml)
[![Release](https://img.shields.io/github/v/release/kzykshmz/ToriGraph)](https://github.com/kzykshmz/ToriGraph/releases/latest)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)

論文やスライドに載せるグラフを作り、フィットや材料科学の解析までできる、Windows 向けの無料ソフトウェアです。[SciDAVis](https://github.com/SciDAVis/scidavis) を元に開発しています。

![ToriGraph の画面。左にワークシート、中央にグラフ、右にオブジェクトマネージャ](screenshots/torigraph_ja.png)

## できること

- 論文 1 段幅・2 段幅やスライドの体裁を、プリセットで一度に整える
- PowerPoint に貼ったグラフを、ダブルクリックで開いて編集し直す
- 曲線フィット、ピーク分離、引張試験・XRD・TDS などの解析をする
- Excel・CSV・装置データ、`.opj` プロジェクト、`.opju` プロジェクトのデータを読み込む
- Python から同じ操作を自動で行う

## インストール

[Releases](https://github.com/kzykshmz/ToriGraph/releases/latest) から `ToriGraph-<バージョン>-win64-setup.exe` をダウンロードして実行してください（Windows 10 / 11、管理者権限は不要）。
解凍して使うポータブル ZIP 版もあります。違いと初回起動時の警告については [はじめてガイド](docs/getting-started.ja.md#1-インストール) をご覧ください。

## 最初の 1 枚

1. `.xlsx` か `.csv` をウィンドウにドロップします（Excel からコピーして `Ctrl+V` でもかまいません）。
2. X と Y の列を選び、画面下の **2Dグラフ** ツールバーで「線 + シンボルプロット」を押します。
3. 軸や曲線をクリックするか、右の **オブジェクトマネージャ** で見た目を直します。
4. グラフを選んで `Ctrl+G` を押すと画像や PDF に保存でき、`Ctrl+J` を押すと PowerPoint 用にコピーできます。

Python では次のように書きます（SDK の導入方法は [Python SDK](python/README.md)）。

```python
import torigraph as tg

with tg.launch() as app:
    t = app.create_table({"x": [0, 1, 2, 3], "y": [0, 210, 405, 480]})
    g = app.plot_xy(t, "x", ["y"], xlabel="Strain (%)", ylabel="Stress (MPa)")
    g.apply_style_preset("isij_85mm")
    g.export("figure1.png", dpi=600)
```

## 知りたいことから探す

| 知りたいこと | ページ |
|---|---|
| **設定項目の意味・既定値・設定例** | [**設定早見表（チートシート）**](docs/cheatsheet.ja.md) |
| インストールから最初のグラフまで | [はじめてガイド](docs/getting-started.ja.md) |
| 使えるグラフと解析 | [機能・解析リファレンス](docs/features-and-analysis.ja.md) |
| PowerPoint との連携 | [PowerPoint 連携ガイド](docs/powerpoint-ole.ja.md) |
| `.opju` / `.opj` からの移行 | [プロジェクト移行ガイド](docs/origin-migration.ja.md) |
| Python での自動化 | [Python SDK](python/README.md) |
| うまく動かないとき | [困ったときは](docs/troubleshooting.ja.md) |
| 操作の流れを動画で見る（約 3 分） | [チュートリアル動画](https://github.com/kzykshmz/ToriGraph/releases/tag/v1.0.0) |
| ビルドと開発 | [INSTALL](INSTALL.md) / [CONTRIBUTING](CONTRIBUTING.md) |

そのほかの資料は [ドキュメント一覧](docs/README.ja.md) に、版ごとの変更点は [ChangeLog](ChangeLog.md) にあります。

## ライセンス

ソースコードは [GPL-2.0-or-later](LICENSE)、配布している実行ファイルは [GPL-3.0-or-later](LICENSE-GPL-3.0.txt) です。無保証で提供しています。
Copyright (C) 2026 Kazuyuki Shimizu / ToriGraph Project、Copyright (C) SciDAVis & QtiPlot Contributors。
詳しくは [ライセンスと商標](docs/licensing.ja.md)、[第三者ライブラリ](THIRD_PARTY_LICENSES.md)、[クレジット](docs/credits.md) をご覧ください。

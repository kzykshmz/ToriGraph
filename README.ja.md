# ToriGraph

[English](README.md) | **日本語**

[![CI](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml/badge.svg)](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml)
[![Release](https://img.shields.io/github/v/release/kzykshmz/ToriGraph?label=%E3%82%A4%E3%83%B3%E3%82%B9%E3%83%88%E3%83%BC%E3%83%A9%E3%83%BC%E3%82%92%E3%83%80%E3%82%A6%E3%83%B3%E3%83%AD%E3%83%BC%E3%83%89)](https://github.com/kzykshmz/ToriGraph/releases/latest)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)
[![Platform: Windows](https://img.shields.io/badge/Platform-Windows%2010%2F11-0078D6.svg)](#インストールwindows)
[![Python SDK](https://img.shields.io/badge/Python%20SDK-3.8%2B-3776AB.svg)](python/README.md)

**ToriGraph 1.1.0** は、[SciDAVis](https://github.com/SciDAVis/scidavis)（QtiPlot 0.9-rc2 由来）をベースに開発されたオープンソースの科学グラフ作成・データ解析ソフトウェアです。論文投稿品質の作図、材料科学・分光解析ワークベンチ、Windows PowerPoint へのネイティブ OLE 埋め込み・再編集（`ToriGraph.Graph.1`）、そしてヘッドレス Python / AI エージェント自動化に対応しています。

![ToriGraph 1.1.0 GUI 1.0.0 ワークスペース画面（日本語 UI）](screenshots/torigraph_ja.png)

---

## 主な特徴

- **ワンクリックの直接グラフ編集**: グラフ上の各要素をクリックするだけで、その場で編集できます（`#2563EB` のホバー強調とポインタカーソル対応）。4 辺のプロット枠（下 / 左 / 上 / 右の From/To スケール・主目盛り間隔・線幅・内向き目盛り・`Log10`）、目盛り数値（フォント・4 軸一括同期対応のサイズ・太字 / 斜体・色）、軸・グラフタイトル、凡例の各曲線行（テキストと線/記号スタイル）、リッチテキスト注釈（`x₂`・`x²`・ギリシャ文字 `αβγ`、フォント・サイズ・太字 / 斜体・色）を Undo/Redo 対応で直接調整できます。
- **`GUI 1.0.0` 標準ワークスペース・ライブインスペクタ・左右並列表示**: 既定 UI の **`GUI 1.0.0`** では、クラシックなメニューバーと上下左右 4 辺の着脱・フローティング対応ツールバーに加え、左サイドレール（プロジェクトエクスプローラ・結果ログ・コマンドウィンドウ）と、既定幅 `290 px` で自動展開される右側の**オブジェクトマネージャ＋ライブプロパティインスペクタ**を備えています。グラフ作成時は元テーブル（約 38%）とグラフ（約 62%）が重ならないよう左右並列で自動配置され、「**ウィンドウ → 左右に並べて表示**」や標準ツールバーの分割表示ボタン（`split-view` デュオトーンアイコン）からもいつでも再配置できます。従来のタブ型リボンへも「表示 → UI スタイル」「環境設定」、または `--ui-style=torigraph` から切り替え可能です。
- **論文投稿品質の 2D / 3D グラフ作成**: v1.1.0 では新規 2D グラフの既定体裁として `1.0.0` 論文体裁（1 px の正方形プロット枠、四辺内向き目盛り（主目盛り 4 px・副目盛り 2 px）、Arial フォント、透明なレイヤー・キャンバス背景、内容にぴったり合わせたウィンドウサイズ、軸より手前のデータ点描画）を採用しています。4 種のスタイルプリセット（`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`）と 40 種以上のグラフ種（散布図・折れ線・積み上げ/100% 積み上げ棒グラフ＋上端エラーバー・ドロップライン・Y オフセットスタック・連動/拡大インセットレイヤー・箱ひげ/バイオリン・三角図・ウォーターフォール・スペクトログラム・等高線・確率紙・XRD 極点図・3D 曲面など）を備え、高解像度 PNG / TIFF (LZW) / PDF / SVG (mm) / EMF+ / `.pptx` 出力に対応しています *(Qt5 ビルドでは EPS / PS 出力は非対応です)*。
- **Windows PowerPoint ネイティブ OLE 連携（`ToriGraph.Graph.1`）**: グラフをクリップボードへ OLE コピー（`GUI 1.0.0` では `Ctrl+J`、リボン UI では `Ctrl+Shift+O`）したり、GUI の「**PowerPoint へ送る (.pptx)…**」や Python SDK の `to_pptx()` で PowerPoint を起動せずに編集可能な `.pptx` スライドを直接生成したりできます（Zero-COM）。スライド上の埋め込みグラフをダブルクリックすると、ToriGraph でそのまま再編集できます。
- **材料科学・分光解析ワークベンチ**: ピーク自動検出、マルチピーク非線形フィット（組込 58 モデル＋GSL プラグイン 5 種、ピーク形状 11 種・ALS を含むベースライン 5 種）、引張試験解析（ヤング率・0.2% 耐力・UTS・Kocks–Mecking 加工硬化率）、XRD（Scherrer・Williamson–Hall・Kα2 分離・極点図）、Kissinger TDS/DSC、EIS、アレニウス・Tauc プロット、ワイブル解析、平滑化、FFT・ウェーブレット、グラフデジタイザを内蔵しています。複数シート対応ワークブック、他テーブル参照を含む `F(x)=` 数式自動書き換え、リンク単位の再計算モード（自動・手動・なし）、数値列での混在文字列保持、20 種のサンプルデータ、`.xlsx`/`.xlsm` 直接読込、各種装置データおよび `.opju`/`.opj` プロジェクトファイルの読込に対応しています。
- **日本語・英語のバイリンガル UI、内蔵かんたんガイド ＆ 自動アップデート**: `8,780` 項目の日本語辞書を内蔵して起動時から日本語で表示され、英語 UI へも即時に切り替えられます。`F1` キーで内蔵のかんたんガイド（[manual/index.html](manual/index.html) / [英語版](manual/index.en.html)）を開けるほか、「ヘルプ → アップデートを確認…」および「環境設定 → アプリケーション → ソフトウェアの更新」から GitHub Releases を確認できます（24 時間スロットリング・HTTPS ホスト許可リスト・`SHA256SUMS.txt` 参照・SHA-256 検証・Authenticode 検証付き）。
- **Python JSON-RPC 2.0 自動化 SDK（`torigraph`）**: Python 3.8+ 標準ライブラリのみで動作するクライアント SDK（[python/README.md](python/README.md) | [English](python/README.en.md)）により、13 ドメイン 248 メソッドを呼び出せます。NumPy / Pandas / Polars 直接入出力、失敗時ロールバック付き一括実行（`with app.batch():`）、`auto_layout()`、`to_python_script()` を備えています。

---

## チュートリアル動画（約 3 分）

基本の作図からスタイル調整・フィッティング、PowerPoint OLE でのライブ再編集までを紹介する約 3 分のチュートリアル動画（**`ToriGraph-1.0.0-Tutorial.mp4`**）を [GitHub Releases `v1.0.0`](https://github.com/kzykshmz/ToriGraph/releases/tag/v1.0.0) で公開しています（[直接ダウンロード](https://github.com/kzykshmz/ToriGraph/releases/download/v1.0.0/ToriGraph-1.0.0-Tutorial.mp4)）。`GUI 1.0.0` の基本操作をひととおり掴みたいときはまずこちらをご覧ください。

---

## ドキュメントハブ

目的別の全ガイド一覧は [docs/README.md](docs/README.md) にまとめています。各ドキュメントへ直接移動することもできます。

| ドキュメント | 言語 | 内容 |
| --- | --- | --- |
| [ドキュメントハブ](docs/README.md) | EN / JA | 目的・ユーザー別の全ドキュメント総合案内 |
| [はじめての ToriGraph](docs/getting-started.ja.md) | JA | インストール、`GUI 1.0.0` 画面構成、データ取込、作図、書き出しの基本 |
| [Getting Started](docs/getting-started.md) | EN | 英語版の入門ガイド |
| [機能・解析リファレンス（日本語）](docs/features-and-analysis.ja.md) | JA | グラフ種、58+5 フィットモデル、マルチピーク・材料科学・統計解析 |
| [Features & Analysis Reference](docs/features-and-analysis.md) | EN | 機能・解析リファレンス英語版 |
| [PowerPoint OLE ＆ Zero-COM `.pptx`（日本語）](docs/powerpoint-ole.ja.md) | JA | PowerPoint 埋め込み、ダブルクリック再編集、`to_pptx()`、OLE 修復 |
| [PowerPoint OLE & Zero-COM `.pptx`](docs/powerpoint-ole.md) | EN | PowerPoint OLE ガイド英語版 |
| [`.opju`/`.opj` 移行ガイド（日本語）](docs/origin-migration.ja.md) | JA | `.opju`/`.opj` ファイル読込と操作・用語対応表 |
| [`.opju`/`.opj` Migration Guide](docs/origin-migration.md) | EN | `.opju`/`.opj` 移行ガイド英語版 |
| [CLI ＆ 自動化リファレンス（日本語）](docs/cli-and-automation.ja.md) | JA | CLI オプション、環境変数、JSON-RPC 2.0、12 ドメイン API 一覧 |
| [CLI & Automation Reference](docs/cli-and-automation.md) | EN | CLI ＆ 自動化リファレンス英語版 |
| [Python SDK リファレンス（日本語）](python/README.md) | JA | Python 自動化 SDK `torigraph` 完全リファレンス |
| [Python SDK Reference (English)](python/README.en.md) | EN | Python SDK 英語版リファレンス |
| [トラブルシューティング ＆ FAQ（日本語）](docs/troubleshooting.ja.md) | JA | 自動更新、SHA-256 検証、OLE 登録修復、文字化け、HiDPI / OpenGL |
| [Troubleshooting & FAQ](docs/troubleshooting.md) | EN | トラブルシューティング ＆ FAQ 英語版 |
| [アーキテクチャ概要](docs/architecture.md) | EN | 構成要素、OLE / PPTX データフロー、219 テストスイート、CI/CD |
| [ソースからのビルド・パッケージ作成](INSTALL.md) | EN | Windows（`micromamba` / `vcpkg`）・Linux/macOS ビルドとインストーラー作成 |
| [開発・コントリビュートガイド](CONTRIBUTING.md) | EN | 開発フロー、C++/Python 回帰テスト（Suites `1..221`）、ASan、静的検査、翻訳手順 |
| [変更履歴 (Changelog)](ChangeLog.md) | EN / JA | `v1.1.0`・`v1.0.1`・`v1.0.0`・`v3.0.1`・`v3.0.0`・`v2.4.0` のリリースノートと互換性に関する注意 |
| [セキュリティポリシー](SECURITY.md) | EN | サポート対象バージョン（`1.1.x`）、セキュリティ設計、脆弱性報告窓口 |

---

## インストール（Windows）

### 統合インストーラー版（推奨）

**[GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest)** から最新の **`ToriGraph-1.1.0-win64-setup.exe`** をダウンロードして実行してください。

1 本のインストーラーで以下がまとめて導入されます（既定はユーザー単位インストールのため **管理者権限不要**）：

- **ToriGraph 1.1.0 本体**（Qt 5 / GSL / muParser ランタイム、フィットプラグイン、内蔵かんたんガイド、日本語・英語 UI をすべて同梱）
- **PowerPoint / Word 用 OLE サーバー登録（`ToriGraph.Graph.1`）**（スライド上の埋め込みグラフをダブルクリックで再編集）
- **Python 自動化 SDK（`torigraph`）の自動導入**（同梱のオフライン wheel から検出済み Python 3.8+ 環境へ自動インストール、`TORIGRAPH_EXE`・ユーザー `PATH` 設定込み）
- **`.sciprj` ファイル関連付け** およびスタートメニュー修復ショートカット
- **自動アップデート対応**（メニュー「ヘルプ → アップデートを確認…」および「環境設定 → アプリケーション → ソフトウェアの更新」から最新リリースを自動取得・SHA-256 検証・適用）

解凍するだけで使える **ポータブル ZIP 版**（`ToriGraph-1.1.0-win64-portable.zip`）およびチェックサム一覧 **`SHA256SUMS.txt`** も Releases ページで配布しています。

---

## クイックスタート

### 1. Windows OLE サーバーの手動登録（ポータブル版・ソースビルド時のみ）

`ToriGraph.exe` をビルドまたは配置した後、ユーザー単位（`HKCU`・管理者権限不要）で OLE サーバーを登録します。

```powershell
# 現在の登録状態を確認
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect

# OLE サーバーを登録 (ToriGraph.Graph.1)
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install

# 登録解除する場合
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Uninstall
```

### 2. Python 自動化 SDK

```bash
pip install -e ./python
# オプション: PowerPoint ネイティブ OLE デッキ出力 (to_pptx) を使う場合のみ必要
pip install python-pptx
```

```python
import numpy as np
import pandas as pd
import torigraph as tg

with tg.launch(headless=True, language="ja") as app:
    x = np.linspace(0.0, 10.0, 201)
    df = pd.DataFrame({"Time": x, "Signal": np.exp(-0.3 * x) * np.sin(2.0 * x)})
    df.attrs["units"] = {"Time": "s", "Signal": "a.u."}

    g = app.plot_xy(df, "Time", "Signal", style="line", lw=1.8, color="#0072B2")
    g.export("figure1.png", dpi=600)
    # lab_slide_83mm（83.3×83.3 mm・12.9 pt Arial）は配置時に自動で 140%（スライド上 18 pt 相当）になります
    g.to_pptx("slides.pptx", preset="lab_slide_83mm")
```

詳細は [python/README.md](python/README.md)（[English](python/README.en.md)）を参照してください。

### 3. 設定のバックアップ・他 PC への移行・研究室既定設定

- **編集 → 設定を書き出す… / 設定を読み込む… / 設定を初期化…**（リボンの **ツール → 設定ファイル** からも利用可能）で、ToriGraph の全設定を INI ファイルへ書き出し・読み込み・初期化できます。読み込みと初期化は ToriGraph の再起動後に反映されます。
- **研究室既定設定（Lab defaults）**：書き出した設定と同じ形式の `torigraph-lab-defaults.ini`（統一したい項目だけを残したファイル）を `ToriGraph.exe` と同じフォルダに置くと、起動時に未設定の項目へ既定値が補完されます。優先順位は「ユーザー自身の設定 > 研究室既定 > プログラム既定」です。研究室ファイルを更新した際も、更新後も未変更の項目だけが新しい研究室既定に追従し、ユーザー自身が変更した設定は上書きされません（研究室ファイル導入前に保存済みの設定もユーザー自身の設定として扱われます）。

---

## ソースからのビルド

### 開発標準スクリプト（`scripts/dev.ps1`、Windows 推奨）

[INSTALL.md](INSTALL.md) に沿って `.deps` 環境（`micromamba` + Ninja + PCH + `sccache`）を用意している場合は、`scripts/dev.ps1` を使うと `VSLANG=1033` や `TORIGRAPH_NO_OLE_REGISTER=1` を含めて安全にビルド・テストできます。

```powershell
git clone --recursive https://github.com/kzykshmz/ToriGraph.git
cd ToriGraph

# インクリメンタル Release ビルド（CMakePresets.json の "release" プリセットを使用）
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build

# C++ 回帰スイート、Python SDK テスト、品質ゲートの実行
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 78
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 py-test
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 lint
```

### 標準的な CMake / `vcpkg` ビルド（Windows / MSVC）

必要環境：CMake 3.16 以上、Visual Studio（C++17）、Qt 5（5.12 以上 / 5.15：Core, Gui, Widgets, Svg, Network, PrintSupport, Xml, OpenGL, LinguistTools）、GSL、muParser、zlib、Git サブモジュール（`3rdparty/qwt5-qt5`, `3rdparty/liborigin`）。

```powershell
cmake -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkgのパス>/scripts/buildsystems/vcpkg.cmake `
  -DORIGIN_IMPORT=ON -DBUILD_QWT=ON -DBUILD_QWTPLOT3D=ON
cmake --build build --config Release --parallel
```

Linux / macOS でのビルド手順、CMake オプション、インストーラーの作成方法については [INSTALL.md](INSTALL.md) および [CONTRIBUTING.md](CONTRIBUTING.md) を参照してください。

---

## ライセンス

ToriGraph は **SciDAVis** をベースにした派生ソフトウェアです。

- **Copyright (C) 2026 Kazuyuki Shimizu / ToriGraph Project**（ToriGraph による改変・拡張部分）
- **Copyright (C) SciDAVis & QtiPlot Contributors**（元のコードベース。詳細なクレジットは [README.md](README.md#credits) を参照）

本ソフトウェアは **GNU General Public License v2.0 以降（`GPL-2.0-or-later`）** の条件のもとで公開されているフリーソフトウェアです。無保証（WITHOUT ANY WARRANTY）で提供されます。

- ライセンス全文：[LICENSE](LICENSE)（GNU GPL 第 2 版。ソースコードのライセンス）/ [LICENSE-GPL-3.0.txt](LICENSE-GPL-3.0.txt)（GNU GPL 第 3 版。配布バイナリに適用。下記参照）
- **ビルド済みバイナリの配布について**：コンパイル済みバイナリは GSL・Qt 5・liborigin などの GPL-3.0 以降 / LGPL-3.0 ライブラリとリンクされるため、バイナリ全体としては **GNU General Public License v3.0 以降（`GPL-3.0-or-later`）** の条件が適用されます。
- サードパーティライブラリのライセンス一覧：[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)

---

## 商標について

*Origin* および *OriginPro* は OriginLab Corporation の登録商標です。*Microsoft*、*Windows*、*PowerPoint* は Microsoft Corporation の商標または登録商標です。*ISIJ International* は一般社団法人日本鉄鋼協会の刊行物です。ToriGraph は独立したオープンソースプロジェクトであり、これらの企業・団体とは一切関係ありません。

---

## クレジット

ToriGraph は **SciDAVis** および **QtiPlot**（0.9-rc2 時点のコードベース）コミュニティの長年の成果の上に構築されています。元の開発者・ドキュメント執筆者・翻訳者・パッケージ作成者の一覧は [README.md#credits](README.md#credits) に記載しています。

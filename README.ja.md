# ToriGraph

[English](README.md) | **日本語**

[![CI](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml/badge.svg)](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml)
[![Release](https://img.shields.io/github/v/release/kzykshmz/ToriGraph?label=%E3%82%A4%E3%83%B3%E3%82%B9%E3%83%88%E3%83%BC%E3%83%A9%E3%83%BC%E3%82%92%E3%83%80%E3%82%A6%E3%83%B3%E3%83%AD%E3%83%BC%E3%83%89)](https://github.com/kzykshmz/ToriGraph/releases/latest)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)
[![Platform: Windows](https://img.shields.io/badge/Platform-Windows%2010%2F11-0078D6.svg)](#インストールwindows)
[![Python SDK](https://img.shields.io/badge/Python%20SDK-3.8%2B-3776AB.svg)](python/README.md)

**ToriGraph** は、[SciDAVis](https://github.com/SciDAVis/scidavis)（QtiPlot 0.9-rc2 由来）をベースに改変・拡張したオープンソースの科学グラフ作成・データ解析ソフトウェアです。論文投稿品質の作図、材料科学・分光解析ワークベンチ、Windows PowerPoint へのネイティブ OLE 埋め込み・再編集（`ToriGraph.Graph.1`）、およびヘッドレス Python / AI エージェント自動化に対応しています。

![ToriGraph ワークスペース画面（日本語 UI）](screenshots/torigraph_ja.png)

---

## 主な特徴

- **論文投稿品質の 2D / 3D グラフ作成**
  - 正方形プロット枠、四辺内向き目盛り、Arial フォントに加え、v3.0.1 からはレイヤー・キャンバス背景の透明化（塗りつぶしなし）およびデータ点を軸より手前に描く表示を既定としています。
  - 4 種のスタイルプリセット（`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`）と 40 種以上のグラフ種（散布図・折れ線・Y オフセットスタック・連動/拡大インセットレイヤー・箱ひげ/バイオリン・三角図・ウォーターフォール・スペクトログラム・等高線・ワイブル確率紙・XRD 極点図・3D 曲面など）を備えています。高解像度 PNG / TIFF (LZW) / PDF / SVG (mm) / EMF+ / `.pptx` 出力に対応しています *(Qt5 ビルドでは EPS / PS 出力は非対応です)*。
  - キャンバス上の直接操作、枠基準で配置できる「プロットの詳細」・グラフインスペクタドック、カラーパレット管理、ミニツールバー、ページ単位の Undo / Redo を備えたモダンなリボン＋ドック UI を採用しています。
- **Windows PowerPoint ネイティブ OLE 連携（`ToriGraph.Graph.1`）**
  - ベクターグラフを PowerPoint スライドへ OLE オブジェクトとして埋め込み、スライド上でダブルクリックして ToriGraph でそのまま再編集できます。
  - GUI の「**PowerPoint へ送る…**」および Python SDK の `to_pptx()` により、PowerPoint 本体を起動せずクリップボードも汚さずに編集可能な OLE スライド（`.pptx`）を直接生成できます（Zero-COM）。
- **材料科学・分光解析ワークベンチ**
  - ピーク自動検出、マルチピーク非線形フィット（組込 58 モデル＋GSL プラグイン 5 種、ピーク形状 11 種・ALS を含むベースライン 5 種、制約付き/重み付き/ロバスト回帰）、ピーク積分を行います。
  - 引張試験解析（ヤング率・0.2% 耐力・UTS・Kocks–Mecking 加工硬化率）、XRD（Scherrer・Williamson–Hall・Kα2 分離・極点図）、Kissinger TDS/DSC、EIS（ナイキスト/ボード線図）、アレニウス・Tauc プロット、ワイブル解析、Savitzky–Golay / LOWESS / Whittaker 平滑化、FFT・ウェーブレット、グラフデジタイザを内蔵。
  - 複数シート対応ワークブック、Long Name / Units / `F(x)=` 自動再計算（緑のロック）、金属力学特性を中心とした 20 種の組み込みサンプルデータ、複数シート対応の `.xlsx` / `.xlsm` 直接読込、装置データ（CSV / TSV / TXT / DAT / RAS / XY / XYE / UXD / CHI / MPT / DTA）および Origin プロジェクト（`.opju` 標準内蔵、`.opj` / `.ogw` / `.ogm` / `.ogg` / `.org` は `-DORIGIN_IMPORT=ON`）の読込に対応しています。
- **日本語・英語のバイリンガル UI、内蔵かんたんガイド ＆ 自動アップデート**
  - 日本語翻訳辞書（7,622 項目）を内蔵し、起動時から日本語化され、英語 UI への切替も即時に行えます。`F1` キーで内蔵のかんたんガイド（[manual/index.html](manual/index.html) / [英語版](manual/index.en.html)）をすぐ開けます。
  - GitHub Releases と連携した URL 検証・SHA-256・Authenticode 検証付きの自動アップデート機能を内蔵しています。
- **Python JSON-RPC 2.0 自動化 SDK（`torigraph`）**
  - Python 3.8+ 標準ライブラリのみで動作するクライアント SDK（[python/README.md](python/README.md) | [English](python/README.en.md)）。236 個のカタログ済みメソッド（`ping`＋12 ドメイン 235 メソッド）に対応し、NumPy / Pandas（`attrs["units"]` / `attrs["long_names"]`） / Polars 直接入出力、一括実行（`with app.batch():`）、自動レイアウト調整（`auto_layout()`）、再現スクリプト逆生成（`to_python_script()`）を備えています。

---

## ドキュメントハブ

目的別の全ガイド一覧は [docs/README.md](docs/README.md) にまとめています。各ドキュメントへ直接移動することもできます。

| ドキュメント | 言語 | 内容 |
| --- | --- | --- |
| [ドキュメントハブ](docs/README.md) | EN / JA | 目的・ユーザー別の全ドキュメント総合案内 |
| [はじめての ToriGraph](docs/getting-started.ja.md) | JA | インストール、画面構成、データ取込、作図、書き出しの基本 |
| [Getting Started](docs/getting-started.md) | EN | 英語版の入門ガイド |
| [機能・解析リファレンス](docs/features-and-analysis.md) | EN | グラフ種、58+5 フィットモデル、マルチピーク・材料科学・統計解析 |
| [PowerPoint OLE ＆ Zero-COM `.pptx`](docs/powerpoint-ole.md) | EN | PowerPoint 埋め込み、ダブルクリック再編集、`to_pptx()`、OLE 修復 |
| [Origin 移行ガイド](docs/origin-migration.md) | EN | `.opju`/`.opj` 読込と Origin からの操作・用語対応表 |
| [CLI ＆ 自動化リファレンス](docs/cli-and-automation.md) | EN | CLI オプション、環境変数、JSON-RPC 2.0、12 ドメイン API 一覧 |
| [Python SDK リファレンス（日本語）](python/README.md) | JA | `torigraph` クライアント API、`to_pptx()`、バッチ処理・自動配置 |
| [Python SDK Reference (English)](python/README.en.md) | EN | Python SDK 英語版リファレンス |
| [トラブルシューティング ＆ FAQ](docs/troubleshooting.md) | EN | OLE 登録修復、文字化け、HiDPI / OpenGL、互換性の対処法 |
| [アーキテクチャ概要](docs/architecture.md) | EN | 構成要素、OLE / PPTX データフロー、テストスイート、CI/CD |
| [ソースからのビルド・パッケージ作成](INSTALL.md) | EN | Windows（`micromamba` / `vcpkg`）・Linux/macOS ビルドとインストーラー作成 |
| [開発・コントリビュートガイド](CONTRIBUTING.md) | EN | 開発フロー、C++/Python 回帰テスト、ASan、静的検査、翻訳手順 |
| [変更履歴 (Changelog)](ChangeLog.md) | EN / JA | `v3.0.1`・`v3.0.0`・`v2.4.0` のリリースノートと互換性に関する注意 |
| [セキュリティポリシー](SECURITY.md) | EN | サポート対象バージョン、セキュリティ設計、脆弱性報告窓口 |

---

## インストール（Windows）

### 統合インストーラー版（推奨）

**[GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest)** から最新の **`ToriGraph-<version>-win64-setup.exe`** をダウンロードして実行してください。

1 本のインストーラーで以下がまとめて導入されます（既定はユーザー単位インストールのため **管理者権限不要**）：

- **ToriGraph 本体**（Qt 5 / GSL / muParser ランタイム、フィットプラグイン、内蔵かんたんガイド、日本語・英語 UI をすべて同梱）
- **PowerPoint / Word 用 OLE サーバー登録（`ToriGraph.Graph.1`）**（スライド上の埋め込みグラフをダブルクリックで再編集）
- **Python 自動化 SDK（`torigraph`）の自動導入**（同梱のオフライン wheel から検出済み Python 3.8+ 環境へ自動インストール、`TORIGRAPH_EXE`・ユーザー `PATH` 設定込み）
- **`.sciprj` ファイル関連付け** およびスタートメニュー修復ショートカット
- **自動アップデート対応**（メニュー「ヘルプ → アップデートを確認…」から最新インストーラーを自動取得・検証・適用）

解凍するだけで使える **ポータブル ZIP 版**（`ToriGraph-<version>-win64-portable.zip`）も Releases ページで配布しています。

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

# ToriGraph Documentation Hub / ドキュメントハブ

[Repository Overview (English)](../README.md) | [リポジトリ概要 (日本語)](../README.ja.md)

Welcome to the **ToriGraph 1.1.0 (`GUI 1.0.0`)** documentation hub. Guides are organized below by role so you can jump straight to the workflow you need—whether you are plotting your first dataset with direct-click editing and side-by-side tiling in **`GUI 1.0.0`**, creating editable PowerPoint slides, migrating `.opju`/`.opj` projects, automating figures from Python, or contributing C++/Python code.

**ToriGraph 1.1.0（`GUI 1.0.0`）** の総合ドキュメント案内です。**`GUI 1.0.0`** での直接クリック編集・左右並置レイアウトを使った初めての作図・PowerPoint 編集可能 OLE スライド作成・`.opju`/`.opj` プロジェクト移行・Python 自動化・開発コントリビュートの目的別に、日本語・英語の両方から必要な資料へすぐアクセスできます。

---

## Tutorial Video / チュートリアル動画 (~3 min)

- **Watch / Download:** [`ToriGraph-1.0.0-Tutorial.mp4`](https://github.com/kzykshmz/ToriGraph/releases/tag/v1.0.0) *(GitHub Releases `v1.0.0`, 1920×1080, Japanese narration + bilingual JA/EN subtitles)*
- **Chapters:** (1) Welcome to ToriGraph 1.0.0 (`GUI 1.0.0`), (2) Simple Graphing, Styling & Nonlinear Curve Fitting, (3) Editable PowerPoint OLE (`ToriGraph.Graph.1`, `lab_slide_83mm` at 140% / 18 pt, double-click live re-edit, Zero-COM `to_pptx()`), and (4) Bilingual EN/JA Switch, `F1` Quick Guide & SHA-256 Verified Auto-Updater.

---

## 1. New Users / はじめての方

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Getting Started](getting-started.md) | EN | Installation (Windows Installer / Portable ZIP), **`GUI 1.0.0`** workspace & Ribbon switch, `.xlsx`/`.xlsm`/CSV import, `1.0.0` journal defaults, presets, and auto-updates |
| [はじめての ToriGraph](getting-started.ja.md) | JA | インストール、**`GUI 1.0.0`** 画面構成とリボン切替、`.xlsx`/`.xlsm`/CSV 取込、`1.0.0` 論文既定スタイル、プリセット、自動アップデート |
| [Built-In Quick Guide (`F1`)](../manual/index.en.html) | EN | In-app offline quick reference opened with `F1` |
| [内蔵かんたんガイド (`F1`)](../manual/index.html) | JA | アプリ内で `F1` キーからいつでも開ける日本語ガイド |
| [Features & Analysis Reference](features-and-analysis.md) | EN | 40+ plot types, `1.0.0` journal defaults, cross-table formulas, per-link recalculation, numeric mixed text, 58 + 5 fit models, MultiPeakFit, Materials Science workbench, signal processing, and stats |
| [機能・解析リファレンス](features-and-analysis.ja.md) | JA | 40 種以上のグラフ、`1.0.0` 論文既定体裁、クロス表数式、リンク単位再計算、数値列混在テキスト、58+5 種フィット、多重ピーク解析、材料科学ツール群の完全解説 |
| [Troubleshooting & FAQ](troubleshooting.md) | EN | AutoUpdater & `SHA256SUMS.txt`, SmartScreen, OLE repair, HiDPI, OpenGL 3D, and `1.0.0` migration notes |
| [トラブルシューティング & FAQ](troubleshooting.ja.md) | JA | 自動アップデートと `SHA256SUMS.txt`、SmartScreen、OLE 修復、HiDPI、OpenGL 3D、`1.0.0` 移行時の注意点 |

## 2. Project Migration / `.opju`・`.opj` プロジェクト移行

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Project Migration Guide (`.opju` / `.opj`)](origin-migration.md) | EN | Importing `.opju` (built-in, auto-codepage) and `.opj`/`.ogw`/`.ogm`/`.ogg`/`.org` (`-DORIGIN_IMPORT=ON`) into ToriGraph **`GUI 1.0.0`**, plus EN/JA terminology and workflow mapping |
| [プロジェクト移行ガイド (`.opju` / `.opj`)](origin-migration.ja.md) | JA | `.opju`（標準内蔵・文字コード自動判定）および `.opj`/`.ogw`/`.ogm`/`.ogg`/`.org` の ToriGraph **`GUI 1.0.0`** への取込手順と用語・ワークフロー対応表 |

## 3. PowerPoint & Slide Makers / PowerPoint・発表スライド作成

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [PowerPoint OLE & Zero-COM `.pptx`](powerpoint-ole.md) | EN | Embedding `ToriGraph.Graph.1` (`Ctrl+Shift+O` in Ribbon / `Ctrl+J` in `GUI 1.0.0`, **Send to PowerPoint (.pptx)…**, `to_pptx()`), double-click in-place edit, `lab_slide_83mm` (140% = 18 pt), CFB guards, and `register-ole.ps1` |
| [PowerPoint OLE & Zero-COM `.pptx` ガイド](powerpoint-ole.ja.md) | JA | `ToriGraph.Graph.1` 埋め込み（`Ctrl+Shift+O` / `GUI 1.0.0` の `Ctrl+J`、**PowerPoint へ送る (.pptx)…**、`to_pptx()`）、ダブルクリック再編集、`lab_slide_83mm`（140% = 18 pt）、`register-ole.ps1` 修復手順 |
| [Python SDK (`to_pptx`)](../python/README.md) | JA | Zero-COM `.pptx` 生成・差分更新・プリセット指定の実例（[English](../python/README.en.md)） |

## 4. Python & AI Automation Users / Python・AI エージェント自動化

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [CLI & Automation Reference](cli-and-automation.md) | EN | CLI flags (`--ui-style gui_1_0_0`, `--headless`, `--run-python`), exit codes, environment variables, Named Pipe / TCP token auth, and **248 JSON-RPC 2.0 methods across 13 domains** |
| [CLI・自動化リファレンス](cli-and-automation.ja.md) | JA | CLI オプション（`--ui-style gui_1_0_0` 等）、終了コード、環境変数、パイプ・TCP トークン認証、**13 ドメイン 248 JSON-RPC 2.0 メソッド**の一覧 |
| [Python Automation SDK (`torigraph`)](../python/README.en.md) | EN | Zero-dependency Python 3.8+ JSON-RPC 2.0 client, NumPy/Pandas/Polars integration, `with app.batch():`, `auto_layout()`, `to_python_script()`, and `to_pptx()` |
| [Python 自動化 SDK (`torigraph`)](../python/README.md) | JA | `torigraph` SDK のセットアップ、トークン認証、全メソッド表、実践例 |

## 5. Contributors & Maintainers / 開発者・コントリビュータ

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Architecture Overview](architecture.md) | EN | Codebase layout (`v1.1.0`, `GUI 1.0.0`), Qt5/GSL/muParser/netlib BLAS dependencies, OLE & Zero-COM `.pptx` dataflow, **AutoUpdater `SHA256SUMS.txt`**, **219 C++ regression suites (`Suites 1..221`)**, ASan, and CI/CD pipelines |
| [Building & Packaging Guide](../INSTALL.md) | EN | Windows (`micromamba` `.deps` + `scripts/dev.ps1`, `vcpkg`), Linux/macOS builds, CMake options, Version SSOT, and Inno Setup installer packaging |
| [Contributing Guide](../CONTRIBUTING.md) | EN | Development workflow, C++ (`ole_test`) and Python (`pytest-xdist`) test authoring, ASan, static hygiene gates, and Japanese dictionary (`ja_dictionary.tsv`) updates |
| [Agent Conventions (`AGENTS.md`)](../AGENTS.md) | JA | AI エージェント・サブエージェント向け開発規約と安全条件（`TORIGRAPH_NO_OLE_REGISTER=1` 等） |
| [Changelog](../ChangeLog.md) | EN / JA | Release notes for `v1.1.0`, `v1.0.0` (`GUI 1.0.0`), prior `v3.x`/`v2.x` history, and compatibility notices |
| [Security Policy](../SECURITY.md) | EN | Supported versions (`1.1.x`), security model, and private vulnerability reporting |
| [Code of Conduct](../CODE_OF_CONDUCT.md) | EN | Community standards (Contributor Covenant v2.1) |

---

## Quick Document Map / 全ファイル早見表

- **User Guides / ユーザーガイド**: [getting-started.md](getting-started.md) · [getting-started.ja.md](getting-started.ja.md) · [features-and-analysis.md](features-and-analysis.md) · [features-and-analysis.ja.md](features-and-analysis.ja.md) · [powerpoint-ole.md](powerpoint-ole.md) · [powerpoint-ole.ja.md](powerpoint-ole.ja.md) · [origin-migration.md](origin-migration.md) · [origin-migration.ja.md](origin-migration.ja.md) · [troubleshooting.md](troubleshooting.md) · [troubleshooting.ja.md](troubleshooting.ja.md)
- **Automation / 自動化**: [cli-and-automation.md](cli-and-automation.md) · [cli-and-automation.ja.md](cli-and-automation.ja.md) · [python/README.en.md](../python/README.en.md) · [python/README.md](../python/README.md)
- **Engineering & Releases / 開発・リリース**: [architecture.md](architecture.md) · [INSTALL.md](../INSTALL.md) · [CONTRIBUTING.md](../CONTRIBUTING.md) · [ChangeLog.md](../ChangeLog.md) · [SECURITY.md](../SECURITY.md) · [CODE_OF_CONDUCT.md](../CODE_OF_CONDUCT.md)

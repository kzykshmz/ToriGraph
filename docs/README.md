# ToriGraph Documentation Hub / ドキュメントハブ

[Repository Overview (English)](../README.md) | [リポジトリ概要 (日本語)](../README.ja.md)

Welcome to the **ToriGraph (v3.0.1)** documentation hub. Guides are organized below by role so you can jump straight to the workflow you need—whether you are plotting your first dataset, migrating from Origin, building editable PowerPoint decks, automating figures from Python, or contributing C++/Python code.

**ToriGraph (v3.0.1)** の総合ドキュメント案内です。初めての作図・Origin からの移行・PowerPoint スライド作成・Python 自動化・開発コントリビュートの目的別に、必要な資料へすぐアクセスできます。

---

## 1. New Users / はじめての方

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Getting Started](getting-started.md) | EN | Installation (Windows Installer / Portable ZIP), UI tour (Ribbon, Graph Inspector, `Ctrl+K`, `F11` Focus HUD), importing `.xlsx`/`.xlsm`/CSV/instrument files, presets, and exporting |
| [はじめての ToriGraph](getting-started.ja.md) | JA | インストール、UI 構成（リボン・グラフインスペクタ・`Ctrl+K`・`F11` 集中モード）、`.xlsx`/`.xlsm`/CSV 取込、プリセット、画像・ベクター出力の基本 |
| [Built-In Quick Guide (`F1`)](../manual/index.en.html) | EN | In-app quick reference opened with `F1` |
| [内蔵かんたんガイド (`F1`)](../manual/index.html) | JA | アプリ内で `F1` キーから開ける日本語ガイド |
| [Features & Analysis Reference](features-and-analysis.md) | EN | Complete catalog: 40+ plot types, 4 presets, 58 built-in + 5 GSL fit models, MultiPeakFit, Materials Science workbench, signal processing, statistics, and Green Lock recalculation |
| [Troubleshooting & FAQ](troubleshooting.md) | EN | SmartScreen/auto-updater, OLE repair, encoding (`Shift-JIS`/`.opju`), HiDPI/OpenGL, and v3.0.1 compatibility notes |

## 2. Origin / OriginPro Migrators / Origin からの移行

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Origin Migration Guide](origin-migration.md) | EN | Importing `.opju` (built-in, auto-codepage) and `.opj`/`.ogw`/`.ogm`/`.ogg`/`.org` (`-DORIGIN_IMPORT=ON`), plus EN/JA terminology and workflow mapping (Workbooks, Long Name/Units/`F(x)=`, Graph Inspector, Green Lock, Peak Analyzer) |
| [Features & Analysis Reference](features-and-analysis.md) | EN | Detailed comparison of fitting, peak analysis, masking, and materials science tools |

## 3. PowerPoint & Slide Makers / PowerPoint・発表スライド作成

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [PowerPoint OLE & Zero-COM `.pptx`](powerpoint-ole.md) | EN | Embedding `ToriGraph.Graph.1` objects (Clipboard Copy for PowerPoint, GUI **Send to PowerPoint…**, Python `to_pptx()`), double-click re-editing, `lab_slide_83mm` (140% = 18 pt auto-scale), idempotent `alt_text` updates, CFB size guards, and `register-ole.ps1` repair |
| [Getting Started (Export & Slides)](getting-started.md) | EN | Quick overview of presets (`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`) and vector/raster export *(note: EPS/PS is not supported in Qt5 builds)* |
| [Python SDK (`to_pptx`)](../python/README.md) | JA | Zero-COM `.pptx` 生成・差分更新・プリセット指定の実例（[English](../python/README.en.md)） |

## 4. Python & AI Automation Users / Python・AI エージェント自動化

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Python Automation SDK (`torigraph`)](../python/README.en.md) | EN | Zero-dependency Python 3.8+ JSON-RPC 2.0 client, NumPy/Pandas/Polars integration, `with app.batch():`, `auto_layout()`, `to_python_script()`, and `to_pptx()` |
| [Python 自動化 SDK (`torigraph`)](../python/README.md) | JA | `torigraph` SDK のセットアップ、トークン認証、全メソッド表、実践例 |
| [CLI & Automation Reference](cli-and-automation.md) | EN | Full CLI flags, exit codes, environment variables, Named Pipe / Loopback TCP token security, and the 236-method (`ping` + 235 dotted methods across 12 domains) JSON-RPC 2.0 map |

## 5. Contributors & Maintainers / 開発者・コントリビュータ

| Document | Lang | What You Will Learn / 内容 |
| --- | --- | --- |
| [Architecture Overview](architecture.md) | EN | Codebase layout, Qt5/GSL/muParser/netlib BLAS dependencies, OLE & Zero-COM `.pptx` dataflow, 123 C++ regression suites, ASan, and CI/CD pipelines |
| [Building & Packaging Guide](../INSTALL.md) | EN | Windows (`micromamba` `.deps` + `scripts/dev.ps1`, `vcpkg`), Linux/macOS builds, CMake options, Version SSOT, and Inno Setup installer packaging |
| [Contributing Guide](../CONTRIBUTING.md) | EN | Development workflow, C++ (`ole_test`) and Python (`pytest-xdist`) test authoring, ASan, static hygiene gates, and Japanese dictionary (`ja_dictionary.tsv`) updates |
| [Agent Conventions (`AGENTS.md`)](../AGENTS.md) | JA | AI エージェント・サブエージェント向け開発規約と安全条件（`TORIGRAPH_NO_OLE_REGISTER=1` 等） |
| [Changelog](../ChangeLog.md) | EN / JA | Release notes for `v3.0.1`, `v3.0.0`, `v2.4.0`, compatibility notices, and upstream SciDAVis history |
| [Security Policy](../SECURITY.md) | EN | Supported versions (`3.0.x`), security model, and private vulnerability reporting |
| [Code of Conduct](../CODE_OF_CONDUCT.md) | EN | Community standards (Contributor Covenant v2.1) |

---

## Quick Document Map / 全ファイル早見表

- **User Guides / ユーザーガイド**: [docs/getting-started.md](getting-started.md) · [docs/getting-started.ja.md](getting-started.ja.md) · [docs/features-and-analysis.md](features-and-analysis.md) · [docs/powerpoint-ole.md](powerpoint-ole.md) · [docs/origin-migration.md](origin-migration.md) · [docs/troubleshooting.md](troubleshooting.md)
- **Automation / 自動化**: [docs/cli-and-automation.md](cli-and-automation.md) · [python/README.en.md](../python/README.en.md) · [python/README.md](../python/README.md)
- **Engineering & Releases / 開発・リリース**: [docs/architecture.md](architecture.md) · [INSTALL.md](../INSTALL.md) · [CONTRIBUTING.md](../CONTRIBUTING.md) · [ChangeLog.md](../ChangeLog.md) · [SECURITY.md](../SECURITY.md) · [CODE_OF_CONDUCT.md](../CODE_OF_CONDUCT.md)

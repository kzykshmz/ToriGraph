# ToriGraph

**English** | [日本語](README.ja.md)

[![CI](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml/badge.svg)](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml)
[![Release](https://img.shields.io/github/v/release/kzykshmz/ToriGraph?label=Download%20Installer)](https://github.com/kzykshmz/ToriGraph/releases/latest)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)
[![Platform: Windows](https://img.shields.io/badge/Platform-Windows%2010%2F11-0078D6.svg)](#installation-windows)
[![Python SDK](https://img.shields.io/badge/Python%20SDK-3.8%2B-3776AB.svg)](python/README.en.md)

**ToriGraph** is an open-source scientific plotting and data analysis application derived from [SciDAVis](https://github.com/SciDAVis/scidavis) (descended from QtiPlot 0.9-rc2), extended for publication-grade figures, materials science workflows, native Windows PowerPoint OLE embedding (`ToriGraph.Graph.1`), and headless Python / AI-agent automation.

![ToriGraph Workspace (English UI)](screenshots/torigraph_en.png)

---

## Key Features

- **Publication-Ready 2D & 3D Graphing**
  - Journal-ready 2D defaults (v3.0.1): square frame, inward ticks on all four sides, Arial typography, transparent layer/canvas backgrounds (0% opacity white), and data points drawn in front of axes.
  - Built-in style presets (`isij_85mm`, `lab_slide_83mm`, `slide_28pt`, `journal_2col_175mm`), 40+ scientific plot types (scatter/line, stacked Y-offset, dual/multi-layer, linked/inset zoom layers, box/violin/jitter, ternary, waterfall, spectrogram, contour, Weibull probability paper, XRD pole figures, and 3D surfaces), and crisp export to high-DPI PNG, TIFF (LZW), PDF, SVG (mm), EMF+, and `.pptx` *(EPS/PS export is not supported in Qt5 builds)*.
  - Direct canvas manipulation, Origin-style Plot Details (frame-based geometry) and Graph Inspector dock, color palette manager, mini-toolbar, and page-level undo/redo.
- **Native Windows PowerPoint OLE Integration (`ToriGraph.Graph.1`)**
  - Copy and embed editable vector graphs directly into Microsoft PowerPoint slides and double-click to re-open and edit them in ToriGraph.
  - **Zero-COM `.pptx` generation** via both the GUI (**Send to PowerPoint…**) and the Python SDK (`to_pptx`), writing OpenXML `.pptx` packages with OLE2 CFB + EMF previews without launching PowerPoint or touching the clipboard.
- **Materials Science & Spectroscopy Workbench**
  - Multi-peak nonlinear fitting (58 built-in models + 5 GSL plugins; 11 peak profiles and 5 baseline modes including ALS; constrained, weighted, and robust fitting) and peak integration.
  - Built-in analyses for tensile testing (Young's modulus, 0.2% offset yield stress, UTS, Kocks–Mecking work-hardening), XRD (Scherrer, Williamson–Hall, Kα2 stripping, pole figures), Kissinger TDS/DSC, EIS (Nyquist/Bode), Arrhenius & Tauc plots, Weibull reliability analysis, Savitzky–Golay / LOWESS / Whittaker smoothing, FFT/wavelets, and graph digitization.
  - Multi-sheet workbooks with Long Name / Units / `F(x)=` dynamic recalculation ("Green Lock"), 20 built-in materials science & metal mechanics sample datasets, native multi-sheet `.xlsx` / `.xlsm` import, instrument formats (CSV, TSV, TXT, DAT, RAS, XY, XYE, UXD, CHI, MPT, DTA), and Origin project import (`.opju` built-in; `.opj` / `.ogw` / `.ogm` / `.ogg` / `.org` via `-DORIGIN_IMPORT=ON`).
- **Bilingual UI (English / Japanese), Built-In Quick Guide & Auto-Updater**
  - Complete English and Japanese interface with instant live switching (`7,622` dictionary entries), unified ribbon + dock layout, and built-in **F1 Quick Guide** ([manual/index.en.html](manual/index.en.html) / [manual/index.html](manual/index.html)).
  - Built-in GitHub Releases auto-updater with URL allow-list, mandatory SHA-256 verification, and Windows Authenticode checks.
- **Headless Python Automation SDK (`torigraph`)**
  - Zero-dependency pure-Python 3.8+ JSON-RPC 2.0 client ([python/README.en.md](python/README.en.md) | [日本語](python/README.md)) exposing 236 cataloged methods (`ping` + 235 dotted methods across 12 domains), supporting NumPy, Pandas (`attrs["units"]` / `attrs["long_names"]`), Polars, atomic batching (`with app.batch():`), self-healing layout (`auto_layout()`), and reproducible script export (`to_python_script()`).

---

## Documentation Hub

Browse the full documentation portal in [docs/README.md](docs/README.md) or jump directly to a guide:

| Guide / Reference | Language | Description |
| --- | --- | --- |
| [Documentation Hub](docs/README.md) | EN / JA | Complete documentation index organized by user role |
| [Getting Started](docs/getting-started.md) | EN | Installation, UI tour, data import, plotting, and export |
| [Getting Started (日本語)](docs/getting-started.ja.md) | JA | インストール、UI ツアー、データ取込・作図・書き出し入門 |
| [Features & Analysis Reference](docs/features-and-analysis.md) | EN | Plot types, 58+5 fit models, MultiPeakFit, MatSci workbench, stats |
| [PowerPoint OLE & Zero-COM `.pptx`](docs/powerpoint-ole.md) | EN | Embedding, double-click re-editing, `to_pptx()`, and OLE repair |
| [Origin Migration Guide](docs/origin-migration.md) | EN | `.opju`/`.opj` import and Origin-to-ToriGraph workflow mapping |
| [CLI & Automation Reference](docs/cli-and-automation.md) | EN | CLI flags, environment variables, JSON-RPC 2.0, and 12-domain API |
| [Python SDK Reference (English)](python/README.en.md) | EN | `torigraph` client API, `to_pptx()`, batching, and layout helpers |
| [Python SDK Reference (日本語)](python/README.md) | JA | Python 自動化 SDK `torigraph` 完全リファレンス |
| [Troubleshooting & FAQ](docs/troubleshooting.md) | EN | OLE registration, encoding, HiDPI, OpenGL, and compatibility fixes |
| [Architecture Overview](docs/architecture.md) | EN | System components, OLE/PPTX dataflow, test suites, and CI/CD |
| [Building & Packaging Guide](INSTALL.md) | EN | Windows (`micromamba` / `vcpkg`), Linux/macOS builds, and installers |
| [Contributing Guide](CONTRIBUTING.md) | EN | Dev workflow, regression suites, ASan, static hygiene, and i18n |
| [Changelog](ChangeLog.md) | EN / JA | Release notes (`v3.0.1`, `v3.0.0`, `v2.4.0`) and compatibility notes |
| [Security Policy](SECURITY.md) | EN | Supported versions, security model, and private reporting |

---

## Installation (Windows)

### All-in-One Windows Installer (Recommended)

Download the latest **`ToriGraph-<version>-win64-setup.exe`** from **[GitHub Releases](https://github.com/kzykshmz/ToriGraph/releases/latest)** and run it.

The integrated installer sets up everything in one step (per-user installation by default, **no administrator privileges required**):

- **ToriGraph** desktop application (all Qt5 / GSL / muParser runtimes, fit plugins, built-in F1 Quick Guide, and English/Japanese translations bundled)
- **Windows OLE Server (`ToriGraph.Graph.1`)** registration for PowerPoint / Word double-click in-place graph re-editing
- **Python Automation SDK (`torigraph`)** installed offline into your detected Python 3.8+ environment, plus `TORIGRAPH_EXE` and user `PATH` setup
- **`.sciprj` project file association** and Start Menu repair shortcuts
- **Automatic updates** directly from GitHub Releases (Help → Check for Updates)

A standalone **Portable ZIP** (`ToriGraph-<version>-win64-portable.zip`) is also available on the Releases page.

---

## Quick Start

### 1. Manual OLE Server Registration (Portable / Source Builds Only)

After building or obtaining `ToriGraph.exe`, register the per-user OLE server (`HKCU`, no administrator privileges required):

```powershell
# Inspect current OLE registration
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Inspect

# Install OLE registration (ToriGraph.Graph.1)
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Install

# Uninstall if needed
powershell -ExecutionPolicy Bypass -File scripts/register-ole.ps1 -Mode Uninstall
```

### 2. Python Automation SDK

```bash
pip install -e ./python
# Optional: required only for Zero-COM PowerPoint OLE deck generation (to_pptx)
pip install python-pptx
```

```python
import numpy as np
import pandas as pd
import torigraph as tg

with tg.launch(headless=True) as app:
    x = np.linspace(0.0, 10.0, 201)
    df = pd.DataFrame({"Time": x, "Signal": np.exp(-0.3 * x) * np.sin(2.0 * x)})
    df.attrs["units"] = {"Time": "s", "Signal": "a.u."}

    g = app.plot_xy(df, "Time", "Signal", style="line", lw=1.8, color="#0072B2")
    g.export("figure1.png", dpi=600)
    # lab_slide_83mm (83.3x83.3 mm, 12.9 pt Arial) is auto-placed at 140% (= 18 pt on slide)
    g.to_pptx("slides.pptx", preset="lab_slide_83mm")
```

See [python/README.en.md](python/README.en.md) ([日本語版](python/README.md)) for the full SDK guide.

### 3. Settings: Back Up, Move to Another PC, Lab Defaults

- **Edit → Export Settings… / Import Settings… / Reset Settings…** (also under **Tools → Settings File** on the ribbon) write all ToriGraph settings to an INI file, read them back, or erase them. Import and reset take effect after restarting ToriGraph.
- **Lab defaults:** put a `torigraph-lab-defaults.ini` (same format as an exported file; keep only the keys you want to standardise) in the folder of `ToriGraph.exe`. At start-up its values fill in every setting the user has not set. Priority: the user's own value > lab defaults > built-in default. A revised lab file also updates values that users have left as previously distributed; a setting a user changed is never overwritten. Settings saved before the lab file was installed count as the user's own.

---

## Building from Source

### Developer Workflow (`scripts/dev.ps1`, Recommended on Windows)

With the local `.deps` toolchain (`micromamba` + Ninja + PCH + `sccache`) configured per [INSTALL.md](INSTALL.md), `scripts/dev.ps1` handles MSVC `VSLANG=1033`, `TORIGRAPH_NO_OLE_REGISTER=1`, testing, ASan, and lint gates automatically:

```powershell
git clone --recursive https://github.com/kzykshmz/ToriGraph.git
cd ToriGraph

# Incremental Release build (CMakePresets.json "release" preset)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build

# Run C++ regression suites, Python SDK tests, or quality gates
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 78
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 py-test
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 lint
```

### Standard CMake / `vcpkg` Build (Windows / MSVC)

Requires CMake 3.16+, Visual Studio (C++17), Qt 5 (5.12+ / 5.15: Core, Gui, Widgets, Svg, Network, PrintSupport, Xml, OpenGL, LinguistTools), GSL, muParser, zlib, and Git submodules (`3rdparty/qwt5-qt5`, `3rdparty/liborigin`):

```powershell
cmake -B build -DCMAKE_TOOLCHAIN_FILE=<path-to-vcpkg>/scripts/buildsystems/vcpkg.cmake `
  -DORIGIN_IMPORT=ON -DBUILD_QWT=ON -DBUILD_QWTPLOT3D=ON
cmake --build build --config Release --parallel
```

For Linux/macOS builds, CMake options, and installer packaging, see [INSTALL.md](INSTALL.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

---

## License

ToriGraph is a modified derivative work based on **SciDAVis**.

- **Copyright (C) 2026 Kazuyuki Shimizu / ToriGraph Project** (ToriGraph modifications and extensions)
- **Copyright (C) SciDAVis & QtiPlot Contributors** (original upstream codebase; see [Credits](#credits) below)

This program is free software; you can redistribute it and/or modify it under the terms of the **GNU General Public License** as published by the Free Software Foundation; either **version 2 of the License, or (at your option) any later version** (`GPL-2.0-or-later`).

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

- Full license texts: [LICENSE](LICENSE) (GNU GPL version 2, the license of the source code) / [LICENSE-GPL-3.0.txt](LICENSE-GPL-3.0.txt) (GNU GPL version 3, which governs the distributed binaries; see below)
- **Compiled binary distributions**: Because compiled binaries link against GPL-3.0-or-later / LGPL-3.0 libraries (such as GSL, Qt 5, and liborigin), distributed binaries are governed by the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**.
- Third-party library licenses and attributions: [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)

---

## Trademark Notice

*Origin* and *OriginPro* are registered trademarks of OriginLab Corporation. *Microsoft*, *Windows*, and *PowerPoint* are trademarks or registered trademarks of Microsoft Corporation. *ISIJ International* is a publication of The Iron and Steel Institute of Japan. ToriGraph is an independent open-source project and is not affiliated with, endorsed by, or sponsored by any of these organizations.

---

## Credits

ToriGraph builds directly upon the long-standing work of the **SciDAVis** and **QtiPlot** communities. Original upstream credits are preserved below.

### Upstream SciDAVis Developers

The following people have written parts of the SciDAVis source code, ranging from a few lines to large chunks (in alphabetical order):

Tilman Benkert[1], Knut Franke, Miquel Garriga, Arun Narayanankutty, Russell Standish

### Documentation

Knut Franke, Roger Gadiou

### Translations

- Tilman Benkert[1]
- Markus Bongard
- Tobias Burnus
- Rémy Claverie
- f0ma
- Jose Antonio Lorenzo Fernandez
- Pavel Fric
- Jan Helebrant
- Daniel Klaer
- Peter Landgren
- Fellype do Nascimento
- Tomomasa Ohkubo
- Mikhail Shevyakov
- Mauricio Troviano

### Packagers

- Burkhard Bunk (Debian)
- Quentin Denis (SUSE)
- Yu-Hung Lien (Mac OS X)
- Eric Tanguy (Fedora)
- Mauricio Troviano (Windows installer)

### QtiPlot

SciDAVis uses code from QtiPlot, which consisted (at the time of the fork, i.e., QtiPlot 0.9-rc2) of code by the following people:

- Tilman Benkert[1]
- Shen Chen
- Borries Demeler
- José Antonio Lorenzo Fernández
- Knut Franke
- Vasileios Gkanis
- Gudjon Gudjonsson
- Alex Kargovsky
- Michael Mac-Vicar
- Tomomasa Ohkubo
- Aaron Van Tassle
- Branimir Vasilic
- Ion Vasilief
- Vincent Wagelaar

The SciDAVis manual is based on the QtiPlot manual, written by (in alphabetical order): Knut Franke, Roger Gadiou, Ion Vasilief.

*[1] birth name: Tilman Hoener zu Siederdissen*

### Special Thanks

We also acknowledge the open-source projects that make SciDAVis and ToriGraph possible:

- Qt, Qwt, QwtPlot3D, muParser, Python, liborigin, GSL, zlib, GL2PS, Vim, Doxygen

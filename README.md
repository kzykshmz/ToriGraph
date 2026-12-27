# ToriGraph

**English** | [日本語](README.ja.md)

[![CI](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml/badge.svg)](https://github.com/kzykshmz/ToriGraph/actions/workflows/main.yml)
[![Release](https://img.shields.io/github/v/release/kzykshmz/ToriGraph)](https://github.com/kzykshmz/ToriGraph/releases/latest)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)

A free Windows program for making graphs for papers and slides, with curve fitting and materials-science analysis built in. It is based on [SciDAVis](https://github.com/SciDAVis/scidavis).

![ToriGraph window: worksheet on the left, graph in the middle, Object Manager on the right](screenshots/torigraph_en.png)

## What it does

- Sets the size, fonts and line widths for journal columns and slides with one preset
- Puts graphs into PowerPoint that you can double-click and edit again
- Fits curves, separates peaks, and analyses tensile, XRD, TDS and other data
- Reads Excel, CSV, instrument files, `.opj` projects and the data of `.opju` projects
- Does the same work automatically from Python

## Install

Download `ToriGraph-<version>-win64-setup.exe` from [Releases](https://github.com/kzykshmz/ToriGraph/releases/latest) and run it (Windows 10 / 11, no administrator rights needed).
There is also a portable ZIP that runs without installing. [Getting started](docs/getting-started.md#1-install) explains the difference and the warning Windows may show the first time.

## Your first graph

1. Drop an `.xlsx` or `.csv` file onto the window (or copy cells in Excel and press `Ctrl+V`).
2. Select the X and Y columns and click "Line + Symbol Plot" on the **2D Graphs** toolbar at the bottom.
3. Click an axis or a curve, or use the **Object Manager** on the right, to change how it looks.
4. With the graph selected, press `Ctrl+G` to save an image or PDF, or `Ctrl+J` to copy it for PowerPoint.

The same in Python (see [Python SDK](python/README.en.md) for the setup):

```python
import torigraph as tg

with tg.launch() as app:
    t = app.create_table({"x": [0, 1, 2, 3], "y": [0, 210, 405, 480]})
    g = app.plot_xy(t, "x", ["y"], xlabel="Strain (%)", ylabel="Stress (MPa)")
    g.apply_style_preset("isij_85mm")
    g.export("figure1.png", dpi=600)
```

## Find what you need

| I want to know | Page |
|---|---|
| **what a setting means, its default, an example** | [**Settings cheat sheet**](docs/cheatsheet.md) |
| how to install and make a first graph | [Getting started](docs/getting-started.md) |
| which graphs and analyses there are | [Features and analysis](docs/features-and-analysis.md) |
| how to use graphs in PowerPoint | [PowerPoint guide](docs/powerpoint-ole.md) |
| how to move from `.opju` / `.opj` | [Project migration](docs/origin-migration.md) |
| how to automate with Python | [Python SDK](python/README.en.md) |
| what to do when something fails | [Troubleshooting](docs/troubleshooting.md) |
| how it looks in use (3 min video, Japanese with English subtitles) | [Tutorial video](https://github.com/kzykshmz/ToriGraph/releases/tag/v1.0.0) |
| how to build and contribute | [INSTALL](INSTALL.md) / [CONTRIBUTING](CONTRIBUTING.md) |

Everything else is in the [documentation index](docs/README.md); changes in each version are in the [ChangeLog](ChangeLog.md).

## License

The source code is under [GPL-2.0-or-later](LICENSE), the distributed binaries under [GPL-3.0-or-later](LICENSE-GPL-3.0.txt). There is no warranty.
Copyright (C) 2026 Kazuyuki Shimizu / ToriGraph Project. Copyright (C) SciDAVis & QtiPlot Contributors.
See [License and trademarks](docs/licensing.md), [third-party libraries](THIRD_PARTY_LICENSES.md) and [credits](docs/credits.md).

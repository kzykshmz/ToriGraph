# Contributing to ToriGraph

Thank you for contributing to ToriGraph! This guide covers the codebase layout, local development workflow, automated quality gates, test suites, Japanese localization rules, and repository safety policies.

---

## 1. Repository Architecture Overview

| Path | Role |
| --- | --- |
| `libscidavis/` | Core C++/Qt5 static library (`ApplicationWindow`, `MultiLayer`, `Graph`, `Table`, `Matrix`, `Workbook`, `PlotDialog`, `GraphInspectorDock`, `PythonAutomationServer`, `AutoUpdater`, `PptxExport`, `XlsxImport`, `ImportOPJU`, `I18nJapanese`, `future/`). |
| `scidavis/` | Main executable entry point (`ToriGraph.exe` via `src/main.cpp`), resources/icons, Qt translation sources (`translations/`), and the C++ automated regression test runner (`scidavis_ole_test.exe`). |
| `fitPlugins/` | External GSL nonlinear fit plugins (`explin`, `exp_saturation`, `fitRational0`, `fitRational1`, `planck_wavelength`). |
| `python/torigraph/` | Standard-library-only Python JSON-RPC 2.0 SDK (`client.py`) and Zero-COM native OLE `.pptx` slide builder (`pptx.py`), configured via `python/pyproject.toml`. |
| `scripts/` | Developer workflow driver (`dev.ps1`), packaging (`build-windows-installer.ps1`, `install-python-sdk.ps1`), and CI verification gates (`check_version.py`, `check_ja_glossary.py`, `check_static_hygiene.py`). |
| `installer/` | Inno Setup 6 Windows installer definition (`ToriGraph.iss`). |
| `3rdparty/` | Bundled/submodule dependencies (`qwt5-qt5`, `qwtplot3d`, `liborigin`, `minigzip`). |

---

## 2. Development Setup

1. Clone with submodules:
   ```bash
   git clone --recursive https://github.com/kzykshmz/ToriGraph.git
   ```
2. On Windows, create the `micromamba` `.deps` junction and build using [`scripts/dev.ps1`](scripts/dev.ps1) or [`CMakePresets.json`](CMakePresets.json) — see [INSTALL.md](INSTALL.md#2-building-on-windows) for exact steps.
3. On Japanese Windows, **always** prefer `scripts/dev.ps1` over raw `cmake` commands: `dev.ps1` enforces `VSLANG=1033` and wraps CMake inside `chcp 932` so MSVC `/showIncludes` header tracking is never corrupted by UTF-8/CP932 mis-decoding.

---

## 3. Standard Development Commands (`scripts/dev.ps1`)

```powershell
# Configure + incremental Release build (PCH + sccache + detached .pdb)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build

# Run specific C++ regression suite(s) (36..139, 141..221, comma-separated; 54 and 140 unallocated)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 78
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 40,77,78

# Run all 219 C++ regression suites in parallel from a work queue (clipboard suites serialized)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Parallel

# Run MSVC AddressSanitizer in isolated build-asan/
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 asan -Suite 78

# Run Python SDK tests in parallel (pytest-xdist, excluding @slow)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 py-test

# Run all fast static/consistency checks (version SSOT, ja glossary, static hygiene, Ruff)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 lint

# Format or statically analyze modified C++ files
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 format
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 cppcheck -Files libscidavis/src/Foo.cpp
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 tidy -Files libscidavis/src/Foo.cpp

# Full local verification gates (lint + build + test + py-test; gate-parallel overlaps ASan)
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 gate
powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 gate-parallel
```

Useful `dev.ps1` flags: `-BuildDir <dir>` (isolate parallel builds), `-Preset release|asan`, `-TestOnly`, `-NoBuild`, `-Jobs <n>`, `-Notify`.

---

## 4. Coding Standards & Automated Gates

All PRs should pass `scripts/dev.ps1 lint` and conform to:

- **C++ formatting ([`_clang-format`](_clang-format))**: Qt coding style (`ColumnLimit: 100`, `BreakBeforeBraces: Custom`, `BreakBeforeBinaryOperators: NonAssignment`). Run `scripts/dev.ps1 format`.
- **C++ static analysis ([`.clang-tidy`](.clang-tidy))**: Enables `bugprone-*`, `clang-analyzer-core.*`, `clang-analyzer-cplusplus.NewDelete*`, `clang-analyzer-nullability.*`, and `misc-redundant-expression`.
- **C++/Qt static hygiene ([`scripts/check_static_hygiene.py`](scripts/check_static_hygiene.py))**: Enforces 8 recurring ToriGraph rules:
  1. `bare-qsettings`: Use `ApplicationWindow::getSettings()` instead of bare `QSettings var;`.
  2. `omit-group-sep-parse`: Use `QLocale::RejectGroupSeparator` (not `OmitGroupSeparator`) for `.toDouble()` parsing.
  3. `unscoped-stylesheet-bg`: Scope `background`/`background-color` stylesheets on containers with a selector block (`{ ... }`) so popups and tooltips are not corrupted.
  4. `unescaped-ampersand`: Escape literal ` & ` as ` && ` in mnemonic-parsing Qt widgets/actions (`tr("A && B")`).
  5. `ctrl-a-shortcut-scope`: Pass `Qt::WidgetWithChildrenShortcut` (or `Qt::WidgetShortcut`) to `Ctrl+A` `QShortcut` instances.
  6. `addrow-layout-double-amp`: Do not double `&&` in buddy-less `QFormLayout::addRow(QString, QLayout*)` labels.
  7. `deletelater-signal-guard`: Do not call `blockSignals(true)` or 0-arg `disconnect()` shortly before `deleteLater()` (protects Qt5 `QStyleSheetStyleCaches`).
  8. `context-free-i18n-collision`: Do not call context-free `registerExtraTranslation()` on generic multi-context UI terms.
- **Python SDK & scripts ([`python/pyproject.toml`](python/pyproject.toml))**: Ruff (`target-version = "py38"`, `line-length = 120`, rules `E9`, `F`, `B006`, `B012`, `B015`, `B018`, `B023`, `PLE`). Keep `python/torigraph/` free of third-party runtime dependencies (`dependencies = []`, aside from optional `python-pptx` fallback if needed).
- **Version Single Source of Truth ([`scripts/check_version.py`](scripts/check_version.py))**: `CMakeLists.txt` (`project(scidavis VERSION x.y.z)` + `TORIGRAPH_RELEASE_DATE`) must match `python/torigraph/__init__.py` (`__version__`).

---

## 5. Adding C++ Regression Tests (`scidavis_ole_test`)

`scidavis_ole_test` runs **219 regression suites** (`1..221`, skipping `54` and `140` which were never allocated) split across **148 translation units** (`ole_test*.cpp`) in `scidavis/src/`:

- **Legacy inline suites (`1..35`)**: inside [`scidavis/src/ole_test.cpp`](scidavis/src/ole_test.cpp) (run via `--legacy-only`).
- **Modular suites (`36..139` and `141..221`; 184 suites)**:
  - Grouped modules: `ole_test_suites_36_46.cpp`, `47_52.cpp`, `53_63.cpp`, `64_72.cpp`, `73_78.cpp`
  - Per-suite modules: `ole_test_suites_79.cpp` through `ole_test_suites_221.cpp` (excluding `140`)

To add a new suite (e.g. Suite `222`):

1. Create a new file `scidavis/src/ole_test_suites_222.cpp` (do not bloat `ole_test.cpp`) implementing `int runSuite222... (ApplicationWindow *)`.
2. Declare the entry point in [`scidavis/src/ole_test_common.h`](scidavis/src/ole_test_common.h).
3. Register `{ 222, "runSuite222...", &runSuite222... }` in `kModularSuites[]` in [`scidavis/src/ole_test.cpp`](scidavis/src/ole_test.cpp).
4. Add `"src/ole_test_suites_222.cpp"` to `OLE_TEST_SRCS` and append `222` to `_ole_suite_ids` in [`scidavis/CMakeLists.txt`](scidavis/CMakeLists.txt).
5. If the new suite touches the Windows system clipboard, add its suite ID to both `$serialClipboardSet` in [`scripts/dev.ps1`](scripts/dev.ps1) and `kClipboardSuites[]` in `ole_test.cpp` so `test -Parallel` keeps clipboard access serialized.

---

## 6. Adding Python SDK Tests (`python/tests/`)

Tests live in `python/tests/` and are executed with `scripts/dev.ps1 py-test` (or `pytest python/tests`). Available markers in [`python/pyproject.toml`](python/pyproject.toml):

- `@pytest.mark.app`: Drives a real `ToriGraph.exe` process (auto-skipped if `TORIGRAPH_EXE` / executable is unavailable).
- `@pytest.mark.slow`: Long end-to-end verification gates (excluded from default fast runs via `-m "not slow"`).
- `@pytest.mark.gui`: Opens a visible (non-headless) ToriGraph window.
- `@pytest.mark.visual`: Perceptual image/PDF rendering & DPI-invariance checks (requires `Pillow` / `PyMuPDF`).
- `@pytest.mark.fuzz`: Property-based Hypothesis boundary and serialization fuzz tests.

---

## 7. Japanese Translation Workflow

ToriGraph supports English (`en`) and Japanese (`ja`) with live UI switching:

1. **Primary dictionary**: [`libscidavis/src/i18n/ja_dictionary.tsv`](libscidavis/src/i18n/ja_dictionary.tsv) (8,780 verified entries; UTF-8 TSV format: `english<TAB>japanese[<TAB>QtContext]`).
2. **Runtime translator**: `ToriGraphFullJapaneseTranslator` in [`libscidavis/src/I18nJapanese.cpp`](libscidavis/src/I18nJapanese.cpp) loads the TSV, applies context overrides (`registerContextTranslation`) and programmatic entries (`registerExtraTranslation`), and normalizes terminology via `normalizeGlossary`.
3. **Glossary gate**: Whenever you edit Japanese translations, run:
   ```powershell
   python scripts/check_ja_glossary.py
   ```
   Use `--fix` to apply automatic glossary replacements to the TSV, or `--sources` to inspect C++-registered translations. All dictionary rules (consistent terms such as `レイヤー`, `目盛り`, `インスペクタ`, half-width parentheses/colons, plain `OK`, no `&&` in Japanese strings) must pass with zero violations.

---

## 8. Critical Safety Rules

1. **No OLE Registry Pollution (`TORIGRAPH_NO_OLE_REGISTER=1`)**: Always keep `TORIGRAPH_NO_OLE_REGISTER=1` set during development and tests (handled automatically by `scripts/dev.ps1` and `CMakePresets.json`) so dev builds never overwrite the user's installed `HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}` (`ToriGraph.Graph.1`).
2. **No Intel MKL**: Never link or bundle `mkl_rt` in release packages; use netlib BLAS or OpenBLAS.
3. **Zero-COM PowerPoint & Process Safety**: Automated tests and the SDK must never terminate running `POWERPNT.EXE` or Origin processes. `.pptx` export uses Zero-COM OpenXML generation (`PptxExport.cpp` / `torigraph.pptx`).
4. **Build Directory Isolation**: When running parallel builds or multiple agents/worktrees simultaneously, pass `-BuildDir build-worker1` to `scripts/dev.ps1` so build directories do not collide (`sccache` still shares cached object compilations).

---

## 9. Licensing & Attribution

ToriGraph is a derivative work based on **SciDAVis** (which descended from **QtiPlot 0.9-rc2**). Source contributions are licensed under **GPL-2.0-or-later** ([`LICENSE`](LICENSE)); compiled binary distributions are licensed under **GPL-3.0-or-later** ([`LICENSE-GPL-3.0.txt`](LICENSE-GPL-3.0.txt)). Preserve all upstream copyright notices, credits, and [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md) attributions.

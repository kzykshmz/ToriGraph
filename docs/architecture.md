# ToriGraph Architecture & Quality Engineering (v1.1.0)

[Documentation Hub](README.md) · [Features & Analysis](features-and-analysis.md) · [CLI & Automation](cli-and-automation.md) · [Contributing](../CONTRIBUTING.md) · [Install & Build](../INSTALL.md)

This document describes **ToriGraph 1.1.0 (`GUI 1.0.0`)**'s repository layout, build and dependency graph, Windows COM/OLE and Zero-COM `.pptx` dataflow, GitHub Releases AutoUpdater with `SHA256SUMS.txt` verification, C++/Python testing and static-hygiene gates, version single-source-of-truth (SSOT), CI/CD release pipeline, and localization architecture.

---

## 1. Repository Layout

```text
ToriGraph/
├── CMakeLists.txt              # Top-level CMake project & Version SSOT (1.1.0, 2026-12-25)
├── CMakePresets.json           # Release & ASan presets
├── libscidavis/                # Core static library (GUI 1.0.0, Ribbon, plots, fitting, MatSci, RPC, OLE, PPTX, AutoUpdater, i18n)
│   └── src/i18n/               # ja_dictionary.tsv (8,780 entries) & Qt resource
├── scidavis/                   # Executable (ToriGraph.exe), scidavis_ole_test.exe, ja .ts, icons
├── fitPlugins/                 # 5 GSL nonlinear fit shared plugins
├── 3rdparty/                   # Bundled qwt5-qt5, qwtplot3d, liborigin, minigzip
├── python/                     # Pure-stdlib Python SDK (torigraph.client, torigraph.pptx) + 13 test modules
├── scripts/                    # dev.ps1, build-windows-installer.ps1, check_*.py, notify-phone.ps1
├── installer/                  # Inno Setup 6 script (ToriGraph.iss)
├── manual/                     # Built-in F1 quick guide (index.html / index.en.html)
├── docs/                       # Bilingual EN/JA user & developer documentation hub
└── .github/workflows/          # CI (main.yml) & Windows Release (release-windows.yml)
```

---

## 2. Build & Dependency Architecture

- **Languages & Toolchains**: C++17 / C11, CMake $\ge$ 3.16, Ninja + MSVC x64 (with `VSLANG=1033` and CP932 `cmd.exe` wrapper in `scripts/dev.ps1` so Japanese Windows `/showIncludes` header dependencies are never mis-decoded), `sccache` (auto-probed at CMake configure time and disabled if MSVC `/showIncludes` output diverges), C++ precompiled headers (`TORIGRAPH_ENABLE_PCH=ON`), and embedded `/Z7` debug info producing detached `.pdb` symbols (`TORIGRAPH_GENERATE_PDB=ON`).
- **Core Libraries**:
  - **Qt 5.15**: `Core`, `Gui`, `Widgets`, `Svg`, `Network`, `PrintSupport`, `Xml`, `OpenGL`, `LinguistTools`.
  - **Numerical & Expression Engines**: `GSL` + **netlib BLAS/CBLAS** (`libblas=*=*netlib`, `libcblas=*=*netlib`), `muParser`, `zlib` (`1.2.11+` + `3rdparty/minigzip`).
  - **Plotting & Importers**: `3rdparty/qwt5-qt5` (`BUILD_QWT=ON`), `3rdparty/qwtplot3d` (`BUILD_QWTPLOT3D=ON`), `3rdparty/liborigin` (`ORIGIN_IMPORT=ON` for `.opj`/`.ogw`/`.ogm`/`.ogg`/`.org`). `.opju` (`ImportOPJU`) and Excel `.xlsx`/`.xlsm` (`XlsxImport`) importers are built directly into `libscidavis` with no external COM or Office dependency.
  - **5 GSL Fit Plugins** (`fitPlugins/`): `exp_saturation`, `explin`, `fitRational0`, `fitRational1`, `planck_wavelength`.

> [!IMPORTANT]
> **Intel MKL Prohibition**: Release packages and CI strictly use lightweight netlib BLAS (`libblas=*=*netlib`, `libcblas=*=*netlib`). Both `scripts/build-windows-installer.ps1` and `.github/workflows/release-windows.yml` reject any build containing `mkl_*.dll`.

---

## 3. UI Architecture (`GUI 1.0.0` Default + Optional Ribbon)

- **`GUI 1.0.0` (`OriginStyleUiManager`, `OriginStyleMenus`, `OriginStyleToolbars`, `OriginStyleSideRail`)**: ToriGraph 1.1.0's default interface featuring classic dynamic menus, 4-edge toolbars (`Standard`, `Column`, `Format`, `Tools`, `2D Graphs`, `Graph`), left vertical dock side rail, live status bar (target indicator, selection stats, coordinates, clickable Auto Recalculate badge), `GraphMiniToolbar` direct-click popovers, `GraphInspectorDock` (synced `Object Manager` + live `GraphInspectorWidget` with 4 property tabs), and side-by-side `Table | Graph` tiling via `tileWindowsSideBySide()`.
- **Live Switching (`setUiStyleByName`)**: Users and scripts can switch live between `gui_1_0_0` (**`GUI 1.0.0`**) and `torigraph` (7-tab Ribbon + `F11` Focus HUD + `Ctrl+K` Command Palette) via **View → UI Style**, `ConfigDialog`, `--ui-style`, `TORIGRAPH_UI_STYLE`, or `app.set_ui_style(..., persist=False)`.

---

## 4. Windows OLE, Zero-COM `.pptx` & AutoUpdater Dataflow

### Windows OLE & Zero-COM `.pptx`
1. **Interactive COM/OLE (`OleServer.cpp`)**: Registers per-user `HKCU\Software\Classes\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}` (`ProgID: ToriGraph.Graph.1`, legacy alias `SciDAVis.Graph.1`). Copy-for-PowerPoint (`Ctrl+J` on graph in `GUI 1.0.0`, `Ctrl+Shift+O` in Ribbon) places an OLE2 compound document (`IStorage` containing `.sciprj` XML + `CompObj` + `Ole` streams) and a crisp vector EMF (`EmfPaintDevice`) + DIB + PNG preview onto the clipboard. Double-clicking in PowerPoint launches `ToriGraph.exe -Embedding` for live re-editing. Development and test runs set `TORIGRAPH_NO_OLE_REGISTER=1` to avoid mutating the user's installed registration.
2. **Zero-COM `.pptx` Export (`PptxExport.cpp` & `torigraph.pptx`)**: Both the GUI **Send to PowerPoint (.pptx)…** dialog and Python's `to_pptx()` / `export_graphs_to_pptx()` construct OpenXML `.pptx` archives directly in memory/disk—never launching `POWERPNT.EXE` and never touching the clipboard. Size guards enforce PowerPoint's **128 MB per-stream** and **< 256 MB OLE2 CFB** limits.

```mermaid
flowchart TD
    G["ToriGraph Graph (MultiLayer or Graph3D)"] --> D["buildEmbeddedProjectBytes (.sciprj XML)"]
    G --> E["EmfPaintDevice (Vector EMF Preview)"]
    D --> CFB["OLE2 Compound Binary (oleObject.bin, 128 MB stream / 256 MB CFB guards)"]
    E --> PPTX["Zero-COM OpenXML .pptx Writer (PptxExport.cpp / torigraph.pptx)"]
    CFB --> PPTX
    G --> CLIP["Windows Clipboard (Copy for PowerPoint)"]
    CLIP --> PPT["PowerPoint Slide (Double-Click launches ToriGraph -Embedding)"]
    PPTX --> PPT
```

### GitHub Releases AutoUpdater (`AutoUpdater.cpp`) & `SHA256SUMS.txt`
- **Entry Points**: **Help → Check for Updates…**, **Preferences → Options → General → Updates** (`ConfigUpdatesGroup`: startup toggle, pre-release opt-in, **Check for Updates Now…**), and `app.check_updates` RPC. Startup checks throttle to once per 24 hours (`/General/LastAutoUpdateCheckUtc`).
- **Digest Resolution (`parseGitHubReleaseJson` & `extractSha256FromChecksumsText`)**: Queries allow-listed GitHub API URLs over HTTPS (with WinINET / PAC proxy support) and resolves the expected SHA-256 automatically from the asset `digest` field or companion **`SHA256SUMS.txt`** / `.sha256` release assets.
- **Verification & Staging**: Enforces mandatory SHA-256 verification before staging a digest-pinned PowerShell replacement script (`writeWindowsStagingUpdaterScript`). `AutoUpdate/RequireCodeSignature` defaults to `false` (supporting unsigned community releases while preserving optional Authenticode `WinVerifyTrust` policy enforcement and safe manual-download fallback).

---

## 5. Testing & Quality Gate Architecture

### C++ Automated Regression Suite (`scidavis_ole_test.exe`)
- **219 Total Suites across `Suites 1..221` (with Suites `54` and `140` unallocated)**:
  - **35 inline suites** (`1..35`) in `scidavis/src/ole_test.cpp`
  - **184 modular suites** (`36..139` and `141..221`, skipping `54` and `140`) across **148 translation units** in `scidavis/src/`:
    - `ole_test.cpp` (entry point + inline suites `1..35`)
    - 5 grouped modular files: `ole_test_suites_36_46.cpp`, `ole_test_suites_47_52.cpp`, `ole_test_suites_53_63.cpp`, `ole_test_suites_64_72.cpp`, `ole_test_suites_73_78.cpp`
    - 142 per-suite files: `ole_test_suites_79.cpp` through `ole_test_suites_221.cpp` (excluding `140`)
  - All modular suites register in `scidavis/src/ole_test_common.h`, `kModularSuites[]` in `ole_test.cpp`, and `OLE_TEST_SRCS` + `_ole_suite_ids` in `scidavis/CMakeLists.txt`.
  - A `ModalWatchdog` (`kModalWatchdogMs = 20000`) fails runs if an unexpected modal dialog hangs.
- **Parallel Execution (`dev.ps1 test -Parallel`)**: Enumerates `--list-suites`, runs the clipboard-touching suites one after the other in a serial lane, and hands the remaining suites to the free slots from a work queue (one process each, longest first by the times of the last run in `<build dir>/ole_suite_times.txt`).
- **MSVC AddressSanitizer (`dev.ps1 asan`)**: Builds into isolated `build-asan/` with `/fsanitize=address`, `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:allocator_may_return_null=1`, and `kTestTimingScale = 10`.
- **App Launch Smoke (`dev.ps1 smoke`)**: Launches the real `ToriGraph.exe` binary (~10s) to catch startup/linking regressions outside `scidavis_ole_test.exe`.

### Python SDK Test Suite (`python/tests/`)
**13 test modules** executed via `pytest -n auto --dist loadfile`:
`test_app_launch_smoke.py`, `test_e2e_full.py`, `test_e2e_matsci_atlas.py`, `test_gui_replay_sdk.py`, `test_pptx_scale_offline.py`, `test_property_fuzz.py` (Hypothesis), `test_sample_gallery_visual.py`, `test_sdk_api_names.py`, `test_sdk_fixes_offline.py`, `test_sdk_protocol.py`, `test_smoke.py`, `test_visual_regression.py` (Pillow / PyMuPDF), `test_zero_base_live.py`.

### Unified Developer Driver (`scripts/dev.ps1`) & Static Hygiene Gates
- **Subcommands**: `configure`, `build`, `test`, `asan`, `py-test`, `smoke`, `lint`, `format` (`clang-format`), `cppcheck`, `tidy` (`clang-tidy`), `cache-stats`, `gate`, and `gate-parallel`.
- **`dev.ps1 lint` executes 4 checks**:
  1. `scripts/check_version.py` — Version SSOT consistency (`1.1.0`).
  2. `scripts/check_ja_glossary.py` — Japanese dictionary formatting and terminology rules.
  3. `scripts/check_static_hygiene.py` — **8 static C++/Qt hygiene rules**:
     - `bare-qsettings`: Forbids bare `QSettings` outside central helpers (`ApplicationWindow::getSettings()` honours `TORIGRAPH_SETTINGS_INI`).
     - `omit-group-sep-parse`: Flags `QLocale::OmitGroupSeparator` used before `.toDouble()` instead of `RejectGroupSeparator`.
     - `unscoped-stylesheet-bg`: Flags unscoped `setStyleSheet("...background...")` calls that propagate to child popups/`QToolTip`.
     - `unescaped-ampersand`: Flags unescaped ` & ` inside `tr()` passed to mnemonic-parsing widgets/actions.
     - `ctrl-a-shortcut-scope`: Requires `Qt::WidgetWithChildrenShortcut` on `Ctrl+A` `QShortcut` instances.
     - `addrow-layout-double-amp`: Flags literal `&&` inside buddy-less `QFormLayout::addRow(label, layout)`.
     - `deletelater-signal-drop`: Forbids `blockSignals(true)` or 0-arg `disconnect()` shortly before `deleteLater()` (protects Qt5 `QStyleSheetStyleCaches` `destroyed()` tracking).
     - `ambiguous-extra-translation`: Forbids context-free `registerExtraTranslation()` on ambiguous UI words with context-specific overrides.
  4. `ruff check --config python/pyproject.toml` across `python/` and check scripts.

---

## 6. Version SSOT & CI/CD Release Pipeline

### Version Single Source of Truth
Root `CMakeLists.txt` (`project(scidavis VERSION 1.1.0)` and `TORIGRAPH_RELEASE_DATE "2026-12-25"`) is the sole canonical version source:

```mermaid
flowchart LR
    CM["CMakeLists.txt (project VERSION 1.1.0 + TORIGRAPH_RELEASE_DATE)"] --> VCPP["libscidavis/src/version.cpp (generated from version.cpp.in)"]
    CM --> APP["scidavis.appdata.xml (generated)"]
    CM --> CHK["scripts/check_version.py (CI + CMake verify)"]
    PY["python/torigraph/__init__.py (__version__ = 1.1.0)"] --> CHK
    PY --> TOML["python/pyproject.toml (dynamic version)"]
    ISS["installer/ToriGraph.iss (/DMyAppVersion)"] --> CHK
    BWI["scripts/build-windows-installer.ps1"] --> ISS
```

### CI & Windows Release Workflows (`.github/workflows/`)
- **`main.yml` (CI on `main` push/PR)**:
  1. `python-sdk-lint` (`ubuntu-latest`): `check_version.py`, `pip install -e "./python[test]" "ruff>=0.5"`, `pytest python/tests -m "not app"`, `check_ja_glossary.py`, `check_static_hygiene.py`, `ruff check`.
  2. `windows-build-test` (`windows-2022`): MSVC x64, `micromamba` `.deps` junction with Qt 5.15 + netlib BLAS + `sccache`, Release build (`scidavis` + `scidavis_ole_test`), 1920×1080 display setup (`ci-set-display-resolution.ps1`), full `scidavis_ole_test.exe`, and `pytest python/tests -m "not slow" -n auto --dist loadfile`.
- **`release-windows.yml` (Tag `v*` or `workflow_dispatch`)**:
  - **Pinned to `windows-2022`**: Avoids `windows-latest` (Server 2025 / newer MSVC STL) which breaks Qt 5.15 headers (`stdext` errors).
  - Verifies git tag matches CMake `VERSION` via `check_version.py --tag`.
  - Builds `scidavis`, `scidavis_ole_test`, and all 5 `fitPlugins`, then runs full `scidavis_ole_test.exe` and `pytest -m "not slow"` before packaging.
  - Builds `dist/ToriGraph-1.1.0-win64-setup.exe` (Inno Setup 6), `dist/ToriGraph-1.1.0-win64-portable.zip`, and `dist/SHA256SUMS.txt` via `scripts/build-windows-installer.ps1`.
  - **Post-Install Verification Gate**: Runs `/VERYSILENT` install into temp directory, verifies `ToriGraph.exe` + `LICENSE` + `LICENSE-GPL-3.0.txt` + `THIRD_PARTY_LICENSES.md`, **rejects any `mkl_*.dll`**, verifies `HKCU\...\CLSID\{8E6B9541-3C74-4D28-A915-7D84E5A12001}\LocalServer32\ServerExecutable`, and installs the bundled Python wheel to verify `_discover_torigraph_executable()` and `tg.__version__`.
  - Uploads installer, portable ZIP, `SHA256SUMS.txt`, and detached `.pdb` symbols; publishes GitHub Release on real `v*` tag pushes.

---

## 7. Localization Architecture

ToriGraph ships exclusively in **English (`en`)** and **Japanese (`ja`)**, switchable live at runtime (`app.set_language('en'|'ja')`):

1. **Qt Linguist Catalog**: `scidavis/translations/scidavis_ja.ts` compiled to `.qm` at build time.
2. **`ToriGraphFullJapaneseTranslator` (`libscidavis/src/I18nJapanese.cpp`)**: Embedded translator backed by `libscidavis/src/i18n/ja_dictionary.tsv` (**8,780 entries**, UTF-8 `en<TAB>ja[<TAB>context]`) compiled into the `ja_dictionary` Qt resource.
3. **Two-Stage Lookup & Runtime Glossary Normalization**: Context-qualified rows (`context + \x1f + source`) override context-free defaults; code-registered extra translations pass through `normalizeJapaneseGlossary()` using the same runtime-safe rules enforced on `ja_dictionary.tsv` by `scripts/check_ja_glossary.py`.

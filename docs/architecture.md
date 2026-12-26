# Architecture

How ToriGraph is put together: the source tree, the build, the PowerPoint link, updates, tests, releases and translation. For developers. To build it, see [INSTALL.md](../INSTALL.md); to contribute, see [CONTRIBUTING.md](../CONTRIBUTING.md).

[← Documentation](README.md) · [Fast debugging (Japanese)](fast-debugging.md)

- [1. Source tree](#1-source-tree)
- [2. Build and dependencies](#2-build-and-dependencies)
- [3. User interface](#3-user-interface)
- [4. PowerPoint link](#4-powerpoint-link)
- [5. Automation server](#5-automation-server)
- [6. Updates](#6-updates)
- [7. Tests and checks](#7-tests-and-checks)
- [8. Version and releases](#8-version-and-releases)
- [9. Translation](#9-translation)

## 1. Source tree

```text
CMakeLists.txt         top-level project; the only place where the version is set
CMakePresets.json      release, asan and debug presets
libscidavis/           static library with nearly all of the program
  src/i18n/            Japanese dictionary (ja_dictionary.tsv)
scidavis/              ToriGraph.exe (main.cpp), the C++ tests, icons, Qt translations
fitPlugins/            fit functions loaded as plugins (GSL)
3rdparty/              qwt5-qt5, qwtplot3d, liborigin, minigzip
python/                Python SDK (torigraph) and its tests
scripts/               dev.ps1, packaging and checks
installer/             Inno Setup script
manual/                Quick Guide opened with F1
docs/                  documentation
.github/workflows/     CI and release
```

## 2. Build and dependencies

- C++17 and C11, CMake 3.16 or later. Development on Windows uses Ninja and MSVC x64.
- `scripts/dev.ps1` sets `VSLANG=1033` and code page 932, so that Ninja can read the header dependencies from a Japanese MSVC.
- `sccache` is tested when CMake configures, and switched off if it changes the `/showIncludes` output.
- Precompiled headers are on. Debug information uses `/Z7` and is written to separate `.pdb` files.

| Library | Used for |
|---|---|
| Qt 5.15 | user interface, SVG, network, printing, XML, OpenGL |
| GSL with netlib BLAS | numerical work |
| muParser | formulas |
| zlib, minigzip | compressed projects |
| qwt5-qt5, qwtplot3d | 2D and 3D plots |
| liborigin | `.opj`, `.ogw`, `.ogm`, `.ogg`, `.org` (`ORIGIN_IMPORT=ON`) |

`.opju` (`ImportOPJU`) and Excel files (`XlsxImport`) are read by our own code. Neither Origin nor Office is needed.

Intel MKL must not be shipped. The packaging script and the release workflow stop if they find it.

## 3. User interface

There are two interface styles, and `setUiStyleByName` switches between them while the program runs.

| Style | Name | Main classes |
|---|---|---|
| GUI 1.0.0 (default) | `gui_1_0_0`, alias `origin` | `OriginStyleUiManager`, `OriginStyleMenus`, `OriginStyleToolbars`, `OriginStyleSideRail` |
| Ribbon | `torigraph` | the ribbon in `ApplicationWindow` |

Both share `GraphInspectorDock` (object manager and inspector) and `GraphMiniToolbar`.

On Japanese Windows the interface uses BIZ UDPGothic when it is installed. `TORIGRAPH_NO_JA_UI_FONT=1` turns this off. CI installs the font with `scripts/ci-install-biz-udpgothic.ps1`.

## 4. PowerPoint link

There are two ways to get a graph into PowerPoint. Both store the same kind of object, so a double-click opens the graph in ToriGraph.

```mermaid
flowchart TD
    G["Graph"] --> D["Project data (.sciprj)"]
    G --> E["Preview (EMF)"]
    D --> O["OLE2 object"]
    O --> C["Clipboard"]
    E --> C
    C --> P["PowerPoint slide"]
    O --> X[".pptx written directly"]
    E --> X
    X --> P
```

| | Copy and paste | Direct `.pptx` |
|---|---|---|
| Code | `OleServer.cpp` | `PptxExport.cpp` (GUI), `python/torigraph/pptx.py` (SDK) |
| How | puts `Embed Source` with EMF, DIB and PNG on the clipboard | writes the file; starts neither PowerPoint nor COM, and leaves the clipboard alone |

**Registration**

- Class ID `{8E6B9541-3C74-4D28-A915-7D84E5A12001}`, ProgID `ToriGraph.Graph.1`, old alias `SciDAVis.Graph.1`.
- It is written for the current user under `HKCU\Software\Classes`. Windows prefers it to an entry under `HKLM`.
- PowerPoint starts the program with `ToriGraph.exe -Embedding`.
- `scripts/register-ole.ps1 -Mode Inspect | Install | Uninstall` shows, writes or removes the entries.
- Development builds and tests must set `TORIGRAPH_NO_OLE_REGISTER=1`, so that they do not replace the installed program. `dev.ps1` and the CMake presets do this.

**What is embedded, and size limits**

- Normally only the graph and the data it needs (`GraphOnly`). The whole project (`WholeProject`) is optional.
- PowerPoint does not accept a stream of 128 MB or more, and an OLE2 file cannot exceed 256 MB.
- If the whole project is too large, only the graph is embedded. If that is still too large, a picture is placed and a warning is shown.

## 5. Automation server

`PythonAutomationServer*.cpp` answers JSON-RPC 2.0, one message per line. The normal program does not listen; [CLI and automation](cli-and-automation.md#5-connections) describes when it does and how clients authenticate.

`app.describe_api` returns the descriptions held in `PythonAutomationServer.cpp`. When you add a method, update that table, the SDK in `python/torigraph/client.py` and [python/API.md](../python/API.md) together.

## 6. Updates

`AutoUpdater.cpp` looks at GitHub Releases.

- If the user turns it on, it checks at start-up, at most once every 24 hours. It also checks whenever the user or `app.check_updates` asks.
- Only HTTPS addresses of GitHub are allowed.
- The SHA-256 value comes from the release itself or from `SHA256SUMS.txt`. A download that does not match is refused.
- `AutoUpdate/RequireCodeSignature` (default `false`) also asks for a valid Authenticode signature.
- If a release has no SHA-256 value, only its web page is offered. `AutoUpdate/AllowUnverifiedInstall=true` allows installing it all the same.

[SECURITY.md](../SECURITY.md) has the security model.

## 7. Tests and checks

| Part | Command | Notes |
|---|---|---|
| C++ regression tests | `dev.ps1 test` | `scidavis_ole_test.exe`; `--list-suites` shows the suites |
| The same with AddressSanitizer | `dev.ps1 asan` | built in `build-asan/` |
| Start-up of the real program | `dev.ps1 smoke` | the C++ tests do not run `main.cpp` |
| Python SDK | `dev.ps1 py-test` | `python/tests/` |
| Static checks | `dev.ps1 lint` | version, Japanese glossary, C++/Qt rules, documentation, Ruff |
| Everything | `dev.ps1 gate`, `dev.ps1 gate-parallel` | |

- Suites 1 to 35 are in `ole_test.cpp`. Later suites have files of their own and are registered in `kModularSuites[]`.
- `dev.ps1 test -Parallel` runs the suites in several processes. Those that use the clipboard run one after another.
- A dialog that stays open for 20 seconds is closed and the run fails.
- `scripts/check_static_hygiene.py` describes each C++/Qt rule. [CONTRIBUTING.md](../CONTRIBUTING.md#4-coding-rules) has a summary.

## 8. Version and releases

The version and the release date are set in the top-level `CMakeLists.txt`. `python/torigraph/__init__.py` must have the same version. `scripts/check_version.py` compares them, and the build stops if they differ.

| Workflow | Runs on | What it does |
|---|---|---|
| `main.yml` | push and pull request to `main` | static checks, Python tests, Windows build, C++ tests |
| `release-windows.yml` | tag `v*`, or by hand | build, tests, installer, portable ZIP, `SHA256SUMS.txt`, debug symbols |

- The release workflow stays on `windows-2022`, because Qt 5.15 does not build with the newer MSVC of `windows-latest`.
- Before publishing, it installs the new installer silently and checks the files, the OLE registration, the absence of MKL and the Python package.

## 9. Translation

The interface is available in English and Japanese and can be switched while the program runs.

1. `scidavis/translations/scidavis_ja.ts` is the Qt translation.
2. `libscidavis/src/i18n/ja_dictionary.tsv` is the main dictionary: English, Japanese and an optional Qt context, separated by tabs. `ToriGraphFullJapaneseTranslator` in `I18nJapanese.cpp` reads it.
3. An entry with a context wins over one without.

`scripts/check_ja_glossary.py` checks the dictionary for consistent wording.

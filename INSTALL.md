# ToriGraph - Build and Installation Guide

Most end users should install the prebuilt Windows installer or portable ZIP (see [README.md](README.md#installation-windows)).
This guide covers building ToriGraph from source with **CMake** (the only supported build system; legacy qmake files were removed), packaging Windows distributions, and installing the Python SDK.

---

## 1. Requirements

- **CMake** >= 3.16 and a **C++17** compiler (Visual Studio 2022 MSVC x64 on Windows; GCC/Clang on Linux/macOS)
- **Qt 5.15** (`Core`, `Gui`, `Widgets`, `Svg`, `Network`, `PrintSupport`, `Xml`, `OpenGL`, `LinguistTools`)
- **GSL** (linked with **netlib** BLAS or **OpenBLAS**; do **not** redistribute Intel MKL — see [Section 6](#6-windows-installer--portable-zip-packaging))
- **muParser**
- **zlib** >= 1.2.11
- **Git submodules** `3rdparty/qwt5-qt5` and `3rdparty/liborigin`:
  ```bash
  git clone --recursive https://github.com/kzykshmz/ToriGraph.git
  # or inside an existing checkout:
  git submodule update --init --recursive
  ```

---

## 2. Building on Windows

### Option A: `micromamba` `.deps` + `scripts/dev.ps1` / `CMakePresets.json` (Recommended)

This is the exact setup used by GitHub Actions CI ([.github/workflows/main.yml](.github/workflows/main.yml)) and [`scripts/dev.ps1`](scripts/dev.ps1). It handles Visual Studio 2022 `vcvars64.bat`, `VSLANG=1033` + CP932 `/showIncludes` decoding on Japanese Windows, `sccache`, precompiled headers (PCH), and Qt runtime DLL paths automatically.

1. Create a conda-forge environment with `micromamba` (using **netlib** BLAS, not MKL):
   ```powershell
   micromamba create -n torigraph-dev -c conda-forge `
     qt-main=5.15 gsl "libblas=*=*netlib" "libcblas=*=*netlib" `
     muparser zlib ninja cmake sccache `
     python=3.11 numpy pandas python-pptx pytest pytest-xdist hypothesis pillow
   ```
2. Link the environment root as a `.deps` junction in the repository root:
   ```powershell
   $envDir = (micromamba run -n torigraph-dev python -c "import os; print(os.environ['CONDA_PREFIX'])").Trim()
   New-Item -ItemType Junction -Path .deps -Target $envDir
   ```
3. Build and run verification using `scripts/dev.ps1`:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 build
   powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 test -Suite 78
   powershell -ExecutionPolicy Bypass -File scripts/dev.ps1 py-test
   ```
   Or configure/build directly with [`CMakePresets.json`](CMakePresets.json) (`release`, `asan`, or `debug` presets) from an MSVC x64 Developer Command Prompt:
   ```powershell
   cmake --preset release
   cmake --build --preset release
   ```

> [!NOTE]
> `scripts/dev.ps1` and `CMakePresets.json` automatically set `TORIGRAPH_NO_OLE_REGISTER=1` so development builds never overwrite your user's installed `ToriGraph.Graph.1` COM/OLE registry entry.

### Option B: Windows with `vcpkg`

If you manage dependencies via `vcpkg` instead of `micromamba`:

```powershell
vcpkg install qt5-base:x64-windows qt5-svg:x64-windows qt5-tools:x64-windows gsl:x64-windows muparser:x64-windows zlib:x64-windows
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE=<path-to-vcpkg>/scripts/buildsystems/vcpkg.cmake `
  -DORIGIN_IMPORT=ON -DBUILD_QWT=ON -DBUILD_QWTPLOT3D=ON
cmake --build build --target scidavis explin exp_saturation fitRational0 fitRational1 planck_wavelength --parallel
```

---

## 3. Linux & macOS Build Notes

Core plotting, fitting, `.sciprj`/`.opju`/`.xlsx` support, and the Python SDK build on Linux and macOS with Qt 5.15, GSL, muParser, and zlib:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DORIGIN_IMPORT=ON -DBUILD_QWT=ON -DBUILD_QWTPLOT3D=ON
cmake --build build --parallel
```

**Platform differences & Windows-only features:**

- **Windows-only features**:
  - Windows COM OLE Server (`OleServer`, `ToriGraph.Graph.1` in-place embedding)
  - Enhanced Metafile (`EMF`) vector clipboard/file export (`EmfPaintDevice`)
  - Windows Authenticode (`WinVerifyTrust`) signature check in `AutoUpdater`
  - Inno Setup 6 installer packaging (`scripts/build-windows-installer.ps1`)
  - `scidavis_ole_test` automated C++ regression suite executable (`WIN32` only)
- **EPS / PS export**: EPS/PostScript export is **not supported** in Qt 5 builds (removed from `ImageExportDialog` because Qt 5 does not support writing EPS directly; use PDF or SVG instead).

---

## 4. CMake Options

| Option | Default (`CMakeLists.txt`) | Preset / `dev.ps1` | Description |
| --- | --- | --- | --- |
| `ORIGIN_IMPORT` | `OFF` | `ON` | Enable legacy OriginLab import (`.opj`, `.ogw`, `.ogm`, `.ogg`, `.org`) via `liborigin`. Note: `.opju` import is always built in. |
| `BUILD_QWT` | `OFF` (auto `ON` if system `qwt5-qt5` missing) | `ON` | Build bundled `3rdparty/qwt5-qt5` instead of linking a system Qwt5-Qt5 library. |
| `BUILD_QWTPLOT3D` | `ON` | `ON` | Build bundled `3rdparty/qwtplot3d`. |
| `SCRIPTING_MUPARSER` | `ON` | `ON` | Enable muParser mathematical expression & curve scripting. |
| `BUILD_TESTS` | `OFF` | `OFF` | Legacy SciDAVis unit-test flag. `scidavis_ole_test` is built unconditionally on `WIN32`. |
| `TORIGRAPH_USE_CCACHE` | `ON` | `ON` | Auto-detect `sccache` or `ccache` compiler launcher. |
| `TORIGRAPH_ENABLE_PCH` | `ON` | `ON` | Enable C++ precompiled headers for faster rebuilds. |
| `TORIGRAPH_SANITIZE_ADDRESS` | `OFF` | `OFF` (`ON` in `asan`) | Enable AddressSanitizer (`/fsanitize=address` on MSVC; `-fsanitize=address` on GCC/Clang). |
| `TORIGRAPH_GENERATE_PDB` | `ON` | `ON` | Generate detached `.pdb` debug symbols in MSVC Release builds (`/Z7` + `/DEBUG`). |
| `SEARCH_FOR_UPDATES` | `ON` | `ON` | Enable built-in GitHub Releases update checks (`Network` Qt component + `SEARCH_FOR_UPDATES` definition). |
| `DOWNLOAD_LINKS` | `ON` | `ON` | Enable download links in Help menus (`DOWNLOAD_LINKS` definition). |

---

## 5. Version Single Source of Truth (SSOT)

The version is defined once in the top-level [`CMakeLists.txt`](CMakeLists.txt):

- `project( scidavis VERSION x.y.z ... )`
- `set( TORIGRAPH_RELEASE_DATE "YYYY-MM-DD" )`

From this single source:

- `libscidavis/src/version.cpp` is generated at configure time from `libscidavis/src/version.cpp.in` (do not commit a hand-written `version.cpp`).
- `scidavis/scidavis.appdata.xml` and the Windows installer receive the version automatically.
- [`python/torigraph/__init__.py`](python/torigraph/__init__.py) stores `__version__` (and `python/pyproject.toml` reads it dynamically), which must match `CMakeLists.txt`. Both CMake configure and `python scripts/check_version.py` fail on mismatch.

---

## 6. Windows Installer & Portable ZIP Packaging

After building the Release targets (`scidavis` and `fitPlugins`), package the Windows distribution with:

```powershell
pwsh scripts/build-windows-installer.ps1
```

This script:
1. Stages `ToriGraph.exe`, translations, `fitPlugins/`, Qt5/GSL/muParser/MSVC runtime DLLs, `manual/`, `python/`, and license files into `dist/ToriGraph-win64/`.
2. Runs staged smoke checks (`ToriGraph.exe --version` and `ToriGraph.exe --headless --help` with `QT_QPA_PLATFORM=offscreen`).
3. Creates `dist/ToriGraph-<version>-win64-portable.zip`.
4. Compiles [`installer/ToriGraph.iss`](installer/ToriGraph.iss) with **Inno Setup 6** (`ISCC.exe`) if installed to produce `dist/ToriGraph-<version>-win64-setup.exe`.
5. Generates `dist/SHA256SUMS.txt` (used by `AutoUpdater` for integrity verification on GitHub Releases).

> [!WARNING]
> **Intel MKL is strictly prohibited in redistributions.** `scripts/build-windows-installer.ps1` inspects `libcblas.dll`, `libblas.dll`, and `liblapack.dll` and aborts if any references `mkl_rt`. Always build release environments against netlib BLAS (`libblas=*=*netlib` / `libcblas=*=*netlib`) or OpenBLAS.

---

## 7. Python SDK Installation

Install the pure-Python JSON-RPC 2.0 SDK (`torigraph`) in editable or standard mode:

```bash
# Editable install for development
pip install -e ./python

# With test & visual-regression dependencies (pytest, pytest-xdist, hypothesis, ruff, Pillow, PyMuPDF)
pip install -e "./python[dev]"
```

On Windows, [`scripts/install-python-sdk.ps1`](scripts/install-python-sdk.ps1) (invoked automatically by the Inno Setup installer) locates Python 3.8+ (`py -3`, `python`, `python3`) and installs either a bundled wheel (`python/wheels/torigraph-*.whl`) or `./python`. It also supports `-Uninstall` and `-PythonExe <path>`.

---

## 8. License

ToriGraph's source code is distributed under the **GNU General Public License v2.0 or later (`GPL-2.0-or-later`)**; see [`LICENSE`](LICENSE). Binary distributions link against GPL-3.0-or-later / LGPL-3.0 libraries (such as GSL, Qt 5, and liborigin) and are therefore distributed under **GPL-3.0-or-later**; see [`LICENSE-GPL-3.0.txt`](LICENSE-GPL-3.0.txt) and [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md).

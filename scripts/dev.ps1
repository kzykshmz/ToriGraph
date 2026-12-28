<#
.SYNOPSIS
    Unified developer & AI-agent workflow driver for ToriGraph on Windows.
.DESCRIPTION
    Automatically locates Visual Studio 2022 MSVC (vcvars64.bat with VSLANG=1033 to avoid
    CP932 /showIncludes garbling), VS bundled CMake/Ninja/Clang-Tidy/Clang-Format, and
    .tools/dev-env (sccache, cppcheck), then runs the requested subcommand.

.EXAMPLE
    .\scripts\dev.ps1 build
    .\scripts\dev.ps1 test -Suite 78
    .\scripts\dev.ps1 asan -Suite 78
    .\scripts\dev.ps1 py-test
    .\scripts\dev.ps1 smoke
    .\scripts\dev.ps1 smoke -BuildDir D:\other-worktree\build
    .\scripts\dev.ps1 lint
    .\scripts\dev.ps1 gate -Notify
#>
param(
    [Parameter(Position = 0)]
    [ValidateSet("configure", "build", "test", "asan", "py-test", "smoke", "lint", "format", "cppcheck", "tidy", "cache-stats", "sccache-stats", "gate", "gate-parallel")]
    [string]$Action = "build",

    [string]$BuildDir = "",
    [ValidateSet("release", "asan")]
    [string]$Preset = "release",
    [string]$Suite = "",
    [string[]]$Files = @(),
    [switch]$Parallel,
    [int]$Jobs = 8,
    [switch]$TestOnly,
    [switch]$NoBuild,
    [switch]$Slow,
    [switch]$Notify
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Set-Location $repoRoot

function Resolve-SharedRepoDir([string]$SubDir) {
    $local = Join-Path $repoRoot $SubDir
    if (Test-Path -LiteralPath $local) {
        return $local
    }
    try {
        $commonLines = @(& git -C $repoRoot rev-parse --git-common-dir 2>$null)
        $commonDir = if ($commonLines.Count -gt 0) { "$($commonLines[0])".Trim() } else { "" }
        if ($LASTEXITCODE -eq 0 -and $commonDir) {
            $commonAbs = if ([System.IO.Path]::IsPathRooted($commonDir)) {
                $commonDir
            } else {
                [System.IO.Path]::GetFullPath((Join-Path $repoRoot $commonDir))
            }
            $mainRoot = Split-Path -Parent $commonAbs
            $shared = Join-Path $mainRoot $SubDir
            if (Test-Path -LiteralPath $shared) {
                return $shared
            }
        }
    } catch {
        # Fallback to $local below
    }
    return $local
}

$depsRoot = Resolve-SharedRepoDir ".deps"
$toolsRoot = Resolve-SharedRepoDir ".tools"

# Prevent development test runs from overwriting the user's installed OLE registration
$env:TORIGRAPH_NO_OLE_REGISTER = "1"
$env:VSLANG = "1033"

function Initialize-VsBuildEnv {
    $vsCandidates = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools",
        "C:\Program Files\Microsoft Visual Studio\2022\Community",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise"
    )
    $vsRoot = $vsCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $vsRoot) {
        throw "Visual Studio 2022 installation not found."
    }

    $vcvars = Join-Path $vsRoot "VC\Auxiliary\Build\vcvars64.bat"
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        $dump = cmd.exe /c "set VSLANG=1033 && call `"$vcvars`" >nul && set"
        foreach ($line in $dump) {
            if ($line -match "^([^=]+)=(.*)$") {
                [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
            }
        }
    }

    $extraPaths = @(
        (Join-Path $toolsRoot "dev-env\bin"),
        (Join-Path $toolsRoot "dev-env\Library\bin"),
        (Join-Path $toolsRoot "dev-env\Scripts"),
        (Join-Path $toolsRoot "bin"),
        (Join-Path $env:LOCALAPPDATA "Microsoft\WinGet\Links"),
        "C:\Program Files\Cppcheck",
        (Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"),
        (Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"),
        (Join-Path $vsRoot "VC\Tools\Llvm\x64\bin")
    ) | Where-Object { $_ -and (Test-Path $_) }

    foreach ($p in $extraPaths) {
        if (($env:PATH -split ";") -notcontains $p) {
            $env:PATH = "$p;$env:PATH"
        }
    }
}

function Set-QtRuntimeEnv {
    $env:QT_OPENGL = "software"
    # Qt's software backend is not deployed beside the development executable.
    # Resolve the bundled DLL explicitly so hidden/automated 3D exports can create a context.
    $softwareOpenGl = Join-Path $depsRoot "Library\bin\opengl32sw.dll"
    if (-not $env:QT_OPENGL_DLL -and (Test-Path -LiteralPath $softwareOpenGl)) {
        $env:QT_OPENGL_DLL = $softwareOpenGl
    }
    $depsPlugins = Join-Path $depsRoot "Library\plugins\platforms"
    $depsBin = Join-Path $depsRoot "Library\bin"
    if (Test-Path $depsPlugins) {
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $depsPlugins
    }
    if ((Test-Path $depsBin) -and (($env:PATH -split ";") -notcontains $depsBin)) {
        $env:PATH = "$depsBin;$env:PATH"
    }
}

function Invoke-Checked([string]$Label, [scriptblock]$Block) {
    Write-Host "==> $Label" -ForegroundColor Cyan
    & $Block
    if ($LASTEXITCODE -ne 0) {
        throw "$Label failed with exit code $LASTEXITCODE"
    }
}

function Format-ProcessArg([string]$Arg) {
    # PowerShell Start-Process joins -ArgumentList with spaces without quoting spaces/quotes.
    if ($null -eq $Arg -or $Arg -eq "") {
        return '""'
    }
    if ($Arg -notmatch '[\s"]') {
        return $Arg
    }
    $escaped = $Arg -replace '(\\*)"', '$1$1\"'
    $escaped = $escaped -replace '(\\+)$', '$1$1'
    return '"' + $escaped + '"'
}

function Stop-ProcessTree([System.Diagnostics.Process]$Proc) {
    if (-not $Proc) { return }
    try {
        if (-not $Proc.HasExited) {
            # Under $ErrorActionPreference Stop, taskkill's stderr (a child that has just
            # ended) would throw here and replace the original error: send it to nul.
            cmd.exe /c "taskkill /T /F /PID $($Proc.Id) >nul 2>&1"
            $null = $Proc.WaitForExit(10000)
        }
    } catch {
        # Best-effort cleanup inside finally
    }
}

function Remove-TrailingPathSeparators([string]$Path) {
    if ([string]::IsNullOrEmpty($Path)) { return $Path }
    $trimmed = $Path.TrimEnd('\', '/')
    if ($trimmed -eq "" -and ($Path.StartsWith('\') -or $Path.StartsWith('/'))) {
        return $Path.Substring(0, 1)
    }
    if ($trimmed -match '^[A-Za-z]:$') {
        return $trimmed + '\'
    }
    return $trimmed
}

function Format-CmdEnvPath([string]$Value) {
    if ($null -eq $Value) { return "" }
    if ($Value -match '["\r\n]') {
        throw "Path cannot contain double quotes or newlines: $Value"
    }
    # Double trailing backslashes so CRT CommandLineToArgvW inside "%VAR%" does not escape the closing quote.
    return ($Value -replace '(\\+)$', '$1$1')
}

function Invoke-WithCmdEnv([hashtable]$Vars, [scriptblock]$Block) {
    $saved = @{}
    foreach ($name in $Vars.Keys) {
        $saved[$name] = [System.Environment]::GetEnvironmentVariable($name, "Process")
        [System.Environment]::SetEnvironmentVariable($name, $Vars[$name], "Process")
    }
    try {
        & $Block
    } finally {
        foreach ($name in $saved.Keys) {
            [System.Environment]::SetEnvironmentVariable($name, $saved[$name], "Process")
        }
    }
}

$resolvedBuildDir = if ($BuildDir) {
    $BuildDir
} elseif ($Preset -eq "asan" -or $Action -eq "asan") {
    Join-Path $repoRoot "build-asan"
} else {
    Join-Path $repoRoot "build"
}
$resolvedBuildDir = Remove-TrailingPathSeparators $resolvedBuildDir

switch ($Action) {
    { $_ -in @("cache-stats", "sccache-stats") } {
        Initialize-VsBuildEnv
        if (Get-Command ccache -ErrorAction SilentlyContinue) {
            ccache --show-stats
        } elseif (Get-Command sccache -ErrorAction SilentlyContinue) {
            sccache --show-stats
        } else {
            Write-Warning "Neither ccache nor sccache was found on PATH."
        }
    }
    "configure" {
        Initialize-VsBuildEnv
        $prefix = Join-Path $depsRoot "Library"
        $isAsan = ($Preset -eq "asan")
        $bType = if ($isAsan) { "RelWithDebInfo" } else { "Release" }
        $asanFlag = if ($isAsan) { "ON" } else { "OFF" }
        Invoke-Checked "CMake Configure ($bType, ASan=$asanFlag -> $resolvedBuildDir)" {
            # Run CMake inside CP932 cmd.exe so Japanese cl.exe /showIncludes is decoded cleanly
            # even when the parent shell (e.g. Antigravity / UTF-8 PowerShell) uses code page 65001.
            $cmakeCmd = 'chcp 932 >nul && cmake -B "%TG_CMD_BUILD_DIR%" -G Ninja ' +
                "-DCMAKE_BUILD_TYPE=$bType " +
                '-DCMAKE_PREFIX_PATH="%TG_CMD_PREFIX_DIR%" ' +
                "-DORIGIN_IMPORT=ON " +
                "-DBUILD_QWT=ON " +
                "-DBUILD_QWTPLOT3D=ON " +
                "-DBUILD_TESTS=OFF " +
                "-DTORIGRAPH_USE_CCACHE=ON " +
                "-DTORIGRAPH_ENABLE_PCH=ON " +
                "-DTORIGRAPH_SANITIZE_ADDRESS=$asanFlag"
            Invoke-WithCmdEnv @{
                TG_CMD_BUILD_DIR  = Format-CmdEnvPath $resolvedBuildDir
                TG_CMD_PREFIX_DIR = Format-CmdEnvPath $prefix
            } {
                cmd.exe /c $cmakeCmd
            }
        }
    }
    "build" {
        Initialize-VsBuildEnv
        if (-not (Test-Path (Join-Path $resolvedBuildDir "build.ninja"))) {
            & $PSCommandPath configure -Preset $Preset -BuildDir $resolvedBuildDir
        }
        if ($TestOnly) {
            Invoke-Checked "CMake Build Test Target Only ($resolvedBuildDir)" {
                Invoke-WithCmdEnv @{ TG_CMD_BUILD_DIR = Format-CmdEnvPath $resolvedBuildDir } {
                    cmd.exe /c 'chcp 932 >nul && cmake --build "%TG_CMD_BUILD_DIR%" --target scidavis_ole_test --parallel'
                }
            }
        } else {
            Invoke-Checked "CMake Build ($resolvedBuildDir)" {
                Invoke-WithCmdEnv @{ TG_CMD_BUILD_DIR = Format-CmdEnvPath $resolvedBuildDir } {
                    cmd.exe /c 'chcp 932 >nul && cmake --build "%TG_CMD_BUILD_DIR%" --target scidavis scidavis_ole_test explin exp_saturation fitRational0 fitRational1 planck_wavelength --parallel'
                }
            }
        }
    }
    "test" {
        Initialize-VsBuildEnv
        Set-QtRuntimeEnv
        if (-not $env:QT_FONT_DPI) {
            $env:QT_FONT_DPI = "96"
        }
        $testExe = Join-Path $resolvedBuildDir "scidavis\scidavis_ole_test.exe"
        # Rebuild the test executable first (an incremental no-op when nothing changed) so an
        # edited suite or library file is never tested with a stale binary. -NoBuild skips it.
        if (-not $NoBuild -or -not (Test-Path $testExe)) {
            & $PSCommandPath build -TestOnly -Preset $Preset -BuildDir $resolvedBuildDir
        }
        if ($Suite) {
            Invoke-Checked "Run C++ Suite $Suite ($testExe)" {
                & $testExe "--suite=$Suite"
            }
        } elseif ($Parallel) {
            $swAll = [System.Diagnostics.Stopwatch]::StartNew()
            Write-Host "==> Discovering C++ Suites for Parallel Run ($testExe)" -ForegroundColor Cyan
            $listLines = & $testExe "--list-suites"
            if ($LASTEXITCODE -ne 0) {
                throw "Failed to enumerate suites with --list-suites (exit code $LASTEXITCODE)"
            }
            $allModularIds = @()
            foreach ($ln in $listLines) {
                if ($ln -match "^Suite\s+(\d+):") {
                    $allModularIds += [int]$matches[1]
                }
            }
            # Same list as kClipboardSuites[] in scidavis/src/ole_test.cpp (change both).
            $serialClipboardSet = @(47, 48, 51, 56, 59, 60, 61, 68, 71, 73, 75, 78, 117, 120, 137, 150, 165, 179, 225, 234)
            # Work queue: every other suite runs in a process of its own and a free slot takes the next
            # suite, so a few long suites no longer hold up the short ones that shared their fixed
            # bucket. The longest suites of the last run go first (times kept in the build
            # directory); suites without a recorded time go before them.
            $timesFile = Join-Path $resolvedBuildDir "ole_suite_times.txt"
            $suiteTimes = @{}
            if (Test-Path -LiteralPath $timesFile) {
                foreach ($ln in @(Get-Content -LiteralPath $timesFile -ErrorAction SilentlyContinue)) {
                    if ($ln -match '^(\d+) (\d+)$') {
                        $suiteTimes[$matches[1]] = [int64]$matches[2]
                    }
                }
            }
            $parallelQueue = New-Object System.Collections.Queue
            $allModularIds | Where-Object { $serialClipboardSet -notcontains $_ } |
                Sort-Object @{ Expression = { if ($suiteTimes.ContainsKey("$_")) { $suiteTimes["$_"] } else { [int64]::MaxValue } }; Descending = $true }, @{ Expression = { $_ }; Descending = $true } |
                ForEach-Object { $parallelQueue.Enqueue("$_") }
            # The legacy inline suites (1..35) and all clipboard-using modular suites share the
            # Windows clipboard: one lane runs them one after the other, in two processes only (the
            # lane is the longest path, and every start costs seconds). Both always run: a failure
            # in 1..35 must not hide the clipboard suites.
            $serialQueue = New-Object System.Collections.Queue
            $serialQueue.Enqueue("legacy(1..35)")
            $clipboardIds = @($allModularIds | Where-Object { $serialClipboardSet -contains $_ })
            if ($clipboardIds.Count -gt 0) {
                $serialQueue.Enqueue($clipboardIds -join ",")
            }

            $runId = [System.Diagnostics.Process]::GetCurrentProcess().Id
            $logDir = Join-Path $env:TEMP ("torigraph_ctest_par_" + $runId)
            New-Item -ItemType Directory -Force -Path $logDir | Out-Null
            $running = @()
            $failedSuiteIds = @()
            try {
                while ($true) {
                    # Take the finished ones out first ...
                    $stillRunning = @()
                    foreach ($jm in $running) {
                        if (-not $jm.Proc.HasExited) {
                            $stillRunning += $jm
                            continue
                        }
                        $jm.Proc.WaitForExit()
                        $rc = $jm.Proc.ExitCode
                        $ms = [int64]($jm.Proc.ExitTime - $jm.Proc.StartTime).TotalMilliseconds
                        $sec = [Math]::Round($ms / 1000, 1)
                        if ($rc -ne 0) {
                            Write-Host "[FAIL] suite $($jm.Name) rc=$rc (${sec}s)" -ForegroundColor Red
                            $failedIds = @()
                            foreach ($logPath in @($jm.OutLog, $jm.ErrLog)) {
                                if (-not (Test-Path $logPath)) { continue }
                                $logLines = @(Get-Content -Path $logPath -Encoding UTF8)
                                $logLines | Write-Host
                                # The clipboard process runs several suites and names the failed ones.
                                foreach ($ln in $logLines) {
                                    if ($ln -match '^\[SUMMARY\] Failed suites: ([^ ]+)') {
                                        $failedIds += @($matches[1] -split ',' | Where-Object { $_ })
                                    }
                                }
                            }
                            if ($failedIds.Count -eq 0) {
                                # Crashed or aborted before the summary line.
                                $failedIds = @(if ($jm.Name.Contains(",")) { "?($($jm.Name))" } else { $jm.Name })
                            }
                            $failedSuiteIds += $failedIds
                        } else {
                            if (-not $jm.Serial) { $suiteTimes[$jm.Name] = $ms }
                            Write-Host "[PASS] suite $($jm.Name) (${sec}s)" -ForegroundColor Green
                        }
                    }
                    $running = $stillRunning

                    # ... then fill the free slots: one for the serial lane while it has work, the
                    # others (at least one) for the queue.
                    $serialBusy = @($running | Where-Object { $_.Serial }).Count -gt 0
                    $parallelSlots = if ($serialBusy -or $serialQueue.Count -gt 0) { $Jobs - 1 } else { $Jobs }
                    $parallelSlots = [Math]::Max(1, $parallelSlots) - @($running | Where-Object { -not $_.Serial }).Count
                    $toStart = @()
                    if (-not $serialBusy -and $serialQueue.Count -gt 0) {
                        $toStart += [PSCustomObject]@{ Name = $serialQueue.Dequeue(); Serial = $true }
                    }
                    for (; $parallelSlots -gt 0 -and $parallelQueue.Count -gt 0; $parallelSlots--) {
                        $toStart += [PSCustomObject]@{ Name = $parallelQueue.Dequeue(); Serial = $false }
                    }
                    foreach ($item in $toStart) {
                        $isLegacy = $item.Name.StartsWith("legacy")
                        $logBase = Join-Path $logDir $(if ($isLegacy) { "legacy" } elseif ($item.Serial) { "clipboard" } else { "suite" + $item.Name })
                        $suiteArg = if ($isLegacy) { "--legacy-only" } else { "--suite=" + $item.Name }
                        $p = Start-Process -FilePath $testExe -ArgumentList @($suiteArg) -NoNewWindow -PassThru -RedirectStandardOutput "$logBase.out.log" -RedirectStandardError "$logBase.err.log"
                        $null = $p.Handle
                        $running += [PSCustomObject]@{
                            Name = $item.Name
                            Serial = $item.Serial
                            Proc = $p
                            OutLog = "$logBase.out.log"
                            ErrLog = "$logBase.err.log"
                        }
                    }
                    if ($running.Count -eq 0) { break }
                    Start-Sleep -Milliseconds 50
                }
                $swAll.Stop()
                Write-Host ("==> Parallel C++ Suites Finished in {0:F1}s" -f $swAll.Elapsed.TotalSeconds) -ForegroundColor Cyan
                $suiteTimes.Keys | ForEach-Object { "$_ $($suiteTimes[$_])" } |
                    Set-Content -LiteralPath $timesFile -Encoding Ascii -ErrorAction SilentlyContinue
                if ($failedSuiteIds.Count -gt 0) {
                    Write-Host ("[SUMMARY] Failed suites ({0}): {1}" -f $failedSuiteIds.Count, ($failedSuiteIds -join ", ")) -ForegroundColor Red
                    throw ("{0} C++ suite(s) failed: {1}" -f $failedSuiteIds.Count, ($failedSuiteIds -join ", "))
                }
            } finally {
                foreach ($jm in $running) {
                    Stop-ProcessTree $jm.Proc
                }
                Remove-Item -Path $logDir -Recurse -Force -ErrorAction SilentlyContinue
            }
        } else {
            Invoke-Checked "Run Full C++ Suite ($testExe)" {
                & $testExe
            }
        }
    }
    "asan" {
        Initialize-VsBuildEnv
        Set-QtRuntimeEnv
        if (-not $env:QT_FONT_DPI) {
            $env:QT_FONT_DPI = "96"
        }
        $asanDir = if ($BuildDir) { $BuildDir } else { Join-Path $repoRoot "build-asan" }
        $asanDir = Remove-TrailingPathSeparators $asanDir
        if (-not (Test-Path (Join-Path $asanDir "build.ninja"))) {
            & $PSCommandPath configure -Preset asan -BuildDir $asanDir
        }
        $asanTestExe = Join-Path $asanDir "scidavis\scidavis_ole_test.exe"
        if (-not $NoBuild -or -not (Test-Path $asanTestExe)) {
            Invoke-Checked "Build ASan targets ($asanDir)" {
                Invoke-WithCmdEnv @{ TG_CMD_ASAN_DIR = Format-CmdEnvPath $asanDir } {
                    cmd.exe /c 'chcp 932 >nul && cmake --build "%TG_CMD_ASAN_DIR%" --target scidavis scidavis_ole_test --parallel'
                }
            }
        }
        $env:ASAN_OPTIONS = "detect_leaks=0:halt_on_error=1:allocator_may_return_null=1"
        if ($Suite) {
            Invoke-Checked "Run ASan Suite $Suite" {
                & $asanTestExe "--suite=$Suite"
            }
        } else {
            Invoke-Checked "Run ASan Full Suite" {
                & $asanTestExe
            }
        }
    }
    "py-test" {
        Set-QtRuntimeEnv
        $exePath = Join-Path $resolvedBuildDir "scidavis\ToriGraph.exe"
        if (-not (Test-Path $exePath)) {
            throw "ToriGraph.exe not found at $exePath (run 'dev.ps1 build' first)."
        }
        $env:TORIGRAPH_EXE = (Resolve-Path $exePath).Path
        # -Slow (used by gate) adds the long end-to-end tests; one of them opens a window.
        $select = if ($Slow) { @() } else { @("-m", "not slow") }
        Invoke-Checked "Run Python SDK Tests (pytest -n auto)" {
            python -m pytest python/tests @select -n auto --dist loadfile
        }
    }
    "smoke" {
        # Starts the real ToriGraph.exe (headless, with a visible window and via tg.launch):
        # endpoint file written, one sample exported to PNG, exit code 0. The C++ suites never
        # run main.cpp, so this is what catches start-up and shutdown crashes. ~10-20 s.
        Set-QtRuntimeEnv
        if (-not $env:QT_FONT_DPI) {
            $env:QT_FONT_DPI = "96"
        }
        $exePath = Join-Path $resolvedBuildDir "scidavis\ToriGraph.exe"
        if (-not (Test-Path $exePath)) {
            throw "ToriGraph.exe not found at $exePath (run 'dev.ps1 build' first)."
        }
        $env:TORIGRAPH_EXE = (Resolve-Path $exePath).Path
        $env:TORIGRAPH_SMOKE_REQUIRE_EXE = "1"
        Invoke-Checked "Start-up smoke test ($env:TORIGRAPH_EXE)" {
            python -m pytest python/tests/test_app_launch_smoke.py -q --tb=short
        }
    }
    "lint" {
        Invoke-Checked "Check Version Consistency" {
            python scripts/check_version.py
        }
        Invoke-Checked "Check Japanese Glossary" {
            python scripts/check_ja_glossary.py
        }
        Invoke-Checked "Check Static Hygiene Rules" {
            python scripts/check_static_hygiene.py
        }
        Invoke-Checked "Check Documentation" {
            python scripts/check_docs.py
        }
        Invoke-Checked "Run Ruff Linter on Python SDK & Scripts" {
            python -m ruff check --config python/pyproject.toml python scripts/check_version.py scripts/check_ja_glossary.py scripts/check_static_hygiene.py scripts/check_docs.py
        }
    }
    "format" {
        Initialize-VsBuildEnv
        $fileList = @($Files | ForEach-Object { $_ -split "," } | Where-Object { $_ })
        if ($fileList.Count -eq 0) {
            $fileList = @(git diff --name-only --diff-filter=ACMR HEAD | Where-Object { $_ -match "\.(cpp|h)$" })
        }
        if ($fileList.Count -gt 0) {
            Invoke-Checked "Format C++ files with clang-format" {
                & clang-format -i $fileList
            }
        } else {
            Write-Host "No modified C++ files to format."
        }
    }
    "cppcheck" {
        Initialize-VsBuildEnv
        $targets = @($Files | ForEach-Object { $_ -split "," } | Where-Object { $_ })
        if ($targets.Count -eq 0) {
            $targets = @("libscidavis/src/CrashHandler.cpp", "scidavis/src/main.cpp")
        }
        Invoke-Checked "Run cppcheck static analysis" {
            & cppcheck --enable=warning,performance,portability --std=c++17 --library=qt --suppress=missingIncludeSystem --inline-suppr --quiet $targets
        }
    }
    "tidy" {
        Initialize-VsBuildEnv
        $ccJson = Join-Path $resolvedBuildDir "compile_commands.json"
        if (-not (Test-Path $ccJson)) {
            & $PSCommandPath configure -Preset $Preset -BuildDir $resolvedBuildDir
        }
        # Strip MSVC PCH flags (/Yu, /Fp, /FI...cmake_pch.hxx) into a clean compile_commands copy for clang-tidy
        $tidyDir = Join-Path $resolvedBuildDir "clang-tidy-db"
        New-Item -ItemType Directory -Force -Path $tidyDir | Out-Null
        $rawCc = Get-Content -Raw -Path $ccJson -Encoding UTF8
        $cleanCc = $rawCc -replace '/Yu[^\s"]+', '' -replace '/Fp[^\s"]+', '' -replace '/FI[^\s"]*cmake_pch\.hxx', ''
        Set-Content -Path (Join-Path $tidyDir "compile_commands.json") -Value $cleanCc -Encoding UTF8
        $targets = @($Files | ForEach-Object { $_ -split "," } | Where-Object { $_ })
        if ($targets.Count -eq 0) {
            $targets = @("libscidavis/src/CrashHandler.cpp")
        }
        Invoke-Checked "Run clang-tidy" {
            & clang-tidy -p "$tidyDir" $targets
        }
    }
    "gate" {
        & $PSCommandPath lint
        & $PSCommandPath build -BuildDir $resolvedBuildDir
        & $PSCommandPath smoke -BuildDir $resolvedBuildDir
        if ($Suite) {
            & $PSCommandPath test -NoBuild -BuildDir $resolvedBuildDir -Suite $Suite
        } else {
            & $PSCommandPath test -NoBuild -BuildDir $resolvedBuildDir
        }
        & $PSCommandPath py-test -BuildDir $resolvedBuildDir -Slow
    }
    "gate-parallel" {
        $swGate = [System.Diagnostics.Stopwatch]::StartNew()
        & $PSCommandPath lint

        Initialize-VsBuildEnv
        $asanDir = Remove-TrailingPathSeparators (Join-Path $repoRoot "build-asan")
        if (-not (Test-Path (Join-Path $resolvedBuildDir "build.ninja"))) {
            & $PSCommandPath configure -Preset release -BuildDir $resolvedBuildDir
        }
        if (-not (Test-Path (Join-Path $asanDir "build.ninja"))) {
            & $PSCommandPath configure -Preset asan -BuildDir $asanDir
        }

        $runId = [System.Diagnostics.Process]::GetCurrentProcess().Id
        $logDir = Join-Path $env:TEMP ("torigraph_gate_par_" + $runId)
        New-Item -ItemType Directory -Force -Path $logDir | Out-Null
        $pRel = $null
        $pAsan = $null
        $pCpp = $null
        $pPy = $null
        $pAsanRun = $null
        try {
            Write-Host "==> Parallel Build: Release ($resolvedBuildDir) + ASan ($asanDir)" -ForegroundColor Cyan
            $swBuild = [System.Diagnostics.Stopwatch]::StartNew()
            $relOut = Join-Path $logDir "build_rel.out.log"
            $relErr = Join-Path $logDir "build_rel.err.log"
            $asanOut = Join-Path $logDir "build_asan.out.log"
            $asanErr = Join-Path $logDir "build_asan.err.log"
            $savedBuildDir = [System.Environment]::GetEnvironmentVariable("TG_CMD_BUILD_DIR", "Process")
            $savedAsanDir = [System.Environment]::GetEnvironmentVariable("TG_CMD_ASAN_DIR", "Process")
            try {
                [System.Environment]::SetEnvironmentVariable("TG_CMD_BUILD_DIR", (Format-CmdEnvPath $resolvedBuildDir), "Process")
                [System.Environment]::SetEnvironmentVariable("TG_CMD_ASAN_DIR", (Format-CmdEnvPath $asanDir), "Process")
                $pRel = Start-Process -FilePath "cmd.exe" -ArgumentList @("/c", 'chcp 932 >nul && cmake --build "%TG_CMD_BUILD_DIR%" --target scidavis scidavis_ole_test explin exp_saturation fitRational0 fitRational1 planck_wavelength --parallel') -NoNewWindow -PassThru -RedirectStandardOutput $relOut -RedirectStandardError $relErr
                $null = $pRel.Handle
                $pAsan = Start-Process -FilePath "cmd.exe" -ArgumentList @("/c", 'chcp 932 >nul && cmake --build "%TG_CMD_ASAN_DIR%" --target scidavis scidavis_ole_test --parallel') -NoNewWindow -PassThru -RedirectStandardOutput $asanOut -RedirectStandardError $asanErr
                $null = $pAsan.Handle
                $pRel.WaitForExit()
                $pAsan.WaitForExit()
            } finally {
                [System.Environment]::SetEnvironmentVariable("TG_CMD_BUILD_DIR", $savedBuildDir, "Process")
                [System.Environment]::SetEnvironmentVariable("TG_CMD_ASAN_DIR", $savedAsanDir, "Process")
            }
            $swBuild.Stop()
            if ($pRel.ExitCode -ne 0) {
                Get-Content -Path $relOut -Encoding UTF8 | Write-Host
                Get-Content -Path $relErr -Encoding UTF8 | Write-Host
                throw "Release build failed with exit code $($pRel.ExitCode)"
            }
            if ($pAsan.ExitCode -ne 0) {
                Get-Content -Path $asanOut -Encoding UTF8 | Write-Host
                Get-Content -Path $asanErr -Encoding UTF8 | Write-Host
                throw "ASan build failed with exit code $($pAsan.ExitCode)"
            }
            Write-Host ("[PASS] Parallel Release + ASan build ({0:F1}s)" -f $swBuild.Elapsed.TotalSeconds) -ForegroundColor Green

            # A ToriGraph.exe that dies at start-up fails here in seconds instead of after the
            # whole test wave (the C++ suites do not run main.cpp).
            $swSmoke = [System.Diagnostics.Stopwatch]::StartNew()
            & $PSCommandPath smoke -BuildDir $resolvedBuildDir
            Write-Host ("[PASS] Start-up smoke test ({0:F1}s)" -f $swSmoke.Elapsed.TotalSeconds) -ForegroundColor Green

            $testExe = Join-Path $resolvedBuildDir "scidavis\scidavis_ole_test.exe"
            $asanSuites = $Suite
            if (-not $asanSuites) {
                $listOut = & $testExe "--list-suites"
                if ($listOut -match "^Suite\s+80:") {
                    $asanSuites = "53,59,66,77,78,79,80"
                } else {
                    $asanSuites = "53,59,66,77,78,79"
                }
            }

            Write-Host "==> Parallel Test Wave: C++ Parallel Test + pytest (then ASan overlap)" -ForegroundColor Cyan
            $swTests = [System.Diagnostics.Stopwatch]::StartNew()
            $cppOut = Join-Path $logDir "cpp_par.out.log"
            $cppErr = Join-Path $logDir "cpp_par.err.log"
            $pyOut = Join-Path $logDir "py_test.out.log"
            $pyErr = Join-Path $logDir "py_test.err.log"
            $cppArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $PSCommandPath, "test", "-Parallel", "-NoBuild", "-Jobs", "$Jobs", "-BuildDir", $resolvedBuildDir) | ForEach-Object { Format-ProcessArg $_ }
            $pCpp = Start-Process -FilePath "powershell.exe" -ArgumentList $cppArgs -NoNewWindow -PassThru -RedirectStandardOutput $cppOut -RedirectStandardError $cppErr
            $null = $pCpp.Handle
            $pyArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $PSCommandPath, "py-test", "-BuildDir", $resolvedBuildDir) | ForEach-Object { Format-ProcessArg $_ }
            $pPy = Start-Process -FilePath "powershell.exe" -ArgumentList $pyArgs -NoNewWindow -PassThru -RedirectStandardOutput $pyOut -RedirectStandardError $pyErr
            $null = $pPy.Handle

            # Wait for C++ test wave first so clipboard is completely free before ASan Suite 59 runs
            $pCpp.WaitForExit()
            if ($pCpp.ExitCode -ne 0) {
                Get-Content -Path $cppOut -Encoding UTF8 | Write-Host
                Get-Content -Path $cppErr -Encoding UTF8 | Write-Host
                throw "Parallel C++ test wave failed with exit code $($pCpp.ExitCode)"
            }
            Write-Host "[PASS] Parallel C++ test wave" -ForegroundColor Green

            # Now run ASan suites while py-test continues in parallel
            $asanRunOut = Join-Path $logDir "asan_run.out.log"
            $asanRunErr = Join-Path $logDir "asan_run.err.log"
            $asanRunArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $PSCommandPath, "asan", "-NoBuild", "-BuildDir", $asanDir, "-Suite", $asanSuites) | ForEach-Object { Format-ProcessArg $_ }
            $pAsanRun = Start-Process -FilePath "powershell.exe" -ArgumentList $asanRunArgs -NoNewWindow -PassThru -RedirectStandardOutput $asanRunOut -RedirectStandardError $asanRunErr
            $null = $pAsanRun.Handle

            $pAsanRun.WaitForExit()
            $pPy.WaitForExit()
            $swTests.Stop()
            if ($pAsanRun.ExitCode -ne 0) {
                Get-Content -Path $asanRunOut -Encoding UTF8 | Write-Host
                Get-Content -Path $asanRunErr -Encoding UTF8 | Write-Host
                throw "ASan verification ($asanSuites) failed with exit code $($pAsanRun.ExitCode)"
            }
            if ($pPy.ExitCode -ne 0) {
                Get-Content -Path $pyOut -Encoding UTF8 | Write-Host
                Get-Content -Path $pyErr -Encoding UTF8 | Write-Host
                throw "py-test failed with exit code $($pPy.ExitCode)"
            }
            Write-Host ("[PASS] Parallel Test+ASan+Pytest finished in {0:F1}s" -f $swTests.Elapsed.TotalSeconds) -ForegroundColor Green
        } finally {
            # A failed wave throws while the others may still run: stop them with their child
            # processes (cmake/ninja, pytest-xdist workers, ToriGraph.exe) before removing their logs.
            foreach ($child in @($pRel, $pAsan, $pCpp, $pPy, $pAsanRun)) {
                Stop-ProcessTree $child
            }
            Remove-Item -Path $logDir -Recurse -Force -ErrorAction SilentlyContinue
        }
        $swGate.Stop()
        Write-Host ("==> gate-parallel ALL PASSED in {0:F1}s" -f $swGate.Elapsed.TotalSeconds) -ForegroundColor Green
    }
}

if ($Notify) {
    $suffix = if ($Suite) { " (Suite $Suite)" } else { "" }
    & (Join-Path $PSScriptRoot "notify-phone.ps1") -Title "ToriGraph dev.ps1" -Message "Completed: $Action$suffix"
}

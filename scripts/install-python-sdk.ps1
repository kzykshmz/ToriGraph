param(
    [string]$SdkDir = "",
    [string]$PythonExe = "",
    [switch]$Uninstall,
    [switch]$Silent
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

function Write-Info {
    param([string]$Message)
    if (-not $Silent) {
        Write-Host "[ToriGraph Python SDK] $Message"
    }
}

function Resolve-PythonCommand {
    param([string]$Explicit)
    if ($Explicit) {
        if (-not (Test-Path -LiteralPath $Explicit -PathType Leaf)) {
            # a command name such as "python"
            $cmd = Get-Command -Name $Explicit -CommandType Application -ErrorAction SilentlyContinue |
                Select-Object -First 1
            if ($cmd) { return @{ Exe = $cmd.Source; PrefixArgs = @() } }
            [Console]::Error.WriteLine("[ToriGraph Python SDK] Python was not found: $Explicit")
            exit 1
        }
        return @{ Exe = (Resolve-Path -LiteralPath $Explicit).ProviderPath; PrefixArgs = @() }
    }

    $candidates = @(
        @{ Name = "py"; PrefixArgs = @("-3") },
        @{ Name = "python"; PrefixArgs = @() },
        @{ Name = "python3"; PrefixArgs = @() }
    )
    # The commands in WindowsApps are the Python of the Python Install Manager and of the Microsoft
    # Store, or a stub that only opens the Store. The version tells them apart: the stub prints none.
    # The Install Manager must not download a Python for this question.
    # A note of Python on stderr is no failure (Windows PowerShell makes an error of it under "Stop").
    $ErrorActionPreference = "Continue"
    $prevAutoInstall = $env:PYTHON_MANAGER_AUTOMATIC_INSTALL
    $env:PYTHON_MANAGER_AUTOMATIC_INSTALL = "false"
    try {
        foreach ($cand in $candidates) {
            $verArgs = @($cand.PrefixArgs + @("-c", "import sys; print(sys.version_info[0], sys.version_info[1])"))
            foreach ($cmd in @(Get-Command $cand.Name -All -CommandType Application -ErrorAction SilentlyContinue)) {
                try {
                    $out = & $cmd.Source @verArgs 2>$null
                    if ($LASTEXITCODE -eq 0 -and $out) {
                        $parts = ($out.ToString().Trim() -split "\s+")
                        if ($parts.Count -ge 2 -and [int]$parts[0] -eq 3 -and [int]$parts[1] -ge 8) {
                            return @{ Exe = $cmd.Source; PrefixArgs = $cand.PrefixArgs }
                        }
                    }
                } catch {
                    continue
                }
            }
        }
    } finally {
        $env:PYTHON_MANAGER_AUTOMATIC_INSTALL = $prevAutoInstall
    }
    return $null
}

# With -Silent (the installer) a missing Python or a failure of pip is no error.
$failCode = if ($Silent -or $Uninstall) { 0 } else { 1 }

$py = Resolve-PythonCommand -Explicit $PythonExe
if (-not $py) {
    Write-Info "Python 3.8+ was not found on PATH. Skipping automatic torigraph SDK installation."
    Write-Info "You can install it later with: pip install `"$SdkDir`""
    exit $failCode
}

Write-Info "Using Python: $($py.Exe) $($py.PrefixArgs -join ' ')"

if ($Uninstall) {
    # pip writes "WARNING: Skipping torigraph as it is not installed." to stderr. With
    # $ErrorActionPreference = "Stop", Windows PowerShell 5.1 turns redirected native stderr into a
    # terminating error, which would abort the uninstaller. Run pip with "Continue" and never throw.
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        $uArgs = @($py.PrefixArgs + @("-m", "pip", "uninstall", "-y", "torigraph"))
        $null = & $py.Exe @uArgs 2>&1
        if ($LASTEXITCODE -eq 0) {
            Write-Info "Uninstalled torigraph Python SDK (if previously installed)."
        } else {
            Write-Info "pip uninstall exited with code $LASTEXITCODE (the SDK may not have been installed)."
        }
    } catch {
        Write-Info "Could not uninstall the torigraph Python SDK: $($_.Exception.Message)"
    } finally {
        $ErrorActionPreference = $prevEap
    }
    exit 0
}

if (-not $SdkDir) {
    $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
    $installRoot = Split-Path -Parent $scriptDir
    $SdkDir = Join-Path $installRoot "python"
}

if (-not (Test-Path -LiteralPath $SdkDir)) {
    Write-Info "SDK directory not found: $SdkDir"
    exit $failCode
}

# Prefer bundled offline wheel if present
$wheelDir = Join-Path $SdkDir "wheels"
$wheelFile = $null
if (Test-Path -LiteralPath $wheelDir) {
    # Compare the versions as numbers: as text, 1.9.0 comes after 1.10.0.
    $wheelFile = Get-ChildItem -LiteralPath $wheelDir -Filter "torigraph-*.whl" |
        Sort-Object @{ Expression = { ($_.Name -split "-")[1] -as [version] } } -Descending |
        Select-Object -First 1
}

if ($wheelFile) {
    Write-Info "Installing bundled wheel: $($wheelFile.Name)"
    $pipArgs = @($py.PrefixArgs + @("-m", "pip", "install", "--upgrade", "--no-deps", "--force-reinstall", $wheelFile.FullName))
    & $py.Exe @pipArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Info "Retrying with --user..."
        $pipArgsUser = @($py.PrefixArgs + @("-m", "pip", "install", "--user", "--upgrade", "--no-deps", "--force-reinstall", $wheelFile.FullName))
        & $py.Exe @pipArgsUser
    }
} else {
    Write-Info "Installing from source directory: $SdkDir"
    $pipArgs = @($py.PrefixArgs + @("-m", "pip", "install", "--upgrade", "--no-build-isolation", "--no-deps", $SdkDir))
    & $py.Exe @pipArgs
    if ($LASTEXITCODE -ne 0) {
        # A new virtual environment has no setuptools or wheel: let pip download them.
        Write-Info "Retrying with build isolation..."
        $pipArgsIsolated = @($py.PrefixArgs + @("-m", "pip", "install", "--upgrade", "--no-deps", $SdkDir))
        & $py.Exe @pipArgsIsolated
    }
    if ($LASTEXITCODE -ne 0) {
        Write-Info "Retrying with --user..."
        $pipArgsUser = @($py.PrefixArgs + @("-m", "pip", "install", "--user", "--upgrade", "--no-build-isolation", "--no-deps", $SdkDir))
        & $py.Exe @pipArgsUser
    }
}

if ($LASTEXITCODE -eq 0) {
    Write-Info "torigraph Python SDK installed successfully."
} else {
    Write-Info "Warning: pip install exited with code $LASTEXITCODE. You can install manually via pip install `"$SdkDir`"."
    exit $failCode
}
exit 0

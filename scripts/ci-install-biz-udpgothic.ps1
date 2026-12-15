# Installs BIZ UDPGothic (SIL Open Font License 1.1) on a GitHub Actions Windows runner.
#
# ToriGraph's Japanese UI draws kana / kanji in BIZ UDPGothic when the font is installed
# (ModernUiTheme::japaneseUiFamily). Japanese Windows 10/11 ship it, but the windows-2022
# runner does not, so without this step CI checks the Arial + Windows-substitute fallback
# instead of the layout users actually see. Used by .github/workflows/main.yml and
# release-windows.yml before scidavis_ole_test runs.
#
# The files come from google/fonts at a fixed commit (content-addressed, so the bytes cannot
# change under us). The script fails the job when the font is not visible afterwards, so a
# silent fallback cannot hide behind a green run.
$ErrorActionPreference = 'Stop'

$commit = '6ce172f74aa355ea43eb964fa4a91570a4d3064d'
$base = "https://raw.githubusercontent.com/google/fonts/$commit/ofl/bizudpgothic"
$files = @(
    @{ Name = 'BIZUDPGothic-Regular.ttf'; Face = 'BIZ UDPGothic (TrueType)'; Size = 4669688 },
    @{ Name = 'BIZUDPGothic-Bold.ttf'; Face = 'BIZ UDPGothic Bold (TrueType)'; Size = 4640596 }
)

Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class FontInstall {
    [DllImport("gdi32.dll", CharSet = CharSet.Unicode)]
    public static extern int AddFontResource(string lpFileName);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessageTimeout(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam,
                                                   uint fuFlags, uint uTimeout, out IntPtr lpdwResult);
}
"@

$fontsDir = Join-Path $env:WINDIR 'Fonts'
$regKey = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts'
$tmp = Join-Path $env:RUNNER_TEMP 'biz-udpgothic'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null

foreach ($f in $files) {
    $dl = Join-Path $tmp $f.Name
    Invoke-WebRequest -Uri "$base/$($f.Name)" -OutFile $dl -UseBasicParsing
    $len = (Get-Item $dl).Length
    if ($len -ne $f.Size) {
        throw "$($f.Name): expected $($f.Size) bytes, got $len"
    }
    $dst = Join-Path $fontsDir $f.Name
    Copy-Item -Force $dl $dst
    New-ItemProperty -Path $regKey -Name $f.Face -Value $f.Name -PropertyType String -Force | Out-Null
    if ([FontInstall]::AddFontResource($dst) -le 0) {
        throw "AddFontResource failed for $dst"
    }
    Write-Host "Installed $($f.Name) ($len bytes, SHA256 $((Get-FileHash $dl -Algorithm SHA256).Hash))"
}

# Tell running windows the font list changed (HWND_BROADCAST, WM_FONTCHANGE, SMTO_ABORTIFHUNG).
$result = [IntPtr]::Zero
[void][FontInstall]::SendMessageTimeout([IntPtr]0xffff, 0x001D, [IntPtr]::Zero, [IntPtr]::Zero, 0x0002, 1000, [ref]$result)

Add-Type -AssemblyName System.Drawing
$families = (New-Object System.Drawing.Text.InstalledFontCollection).Families | ForEach-Object Name
# A Japanese-locale Windows lists the localized family name instead of the English one.
if (-not ($families | Where-Object { $_ -in @('BIZ UDPGothic', 'BIZ UDPゴシック') })) {
    throw 'BIZ UDPGothic is still not listed among the installed fonts'
}
Write-Host 'BIZ UDPGothic is installed and listed.'

# Packages a Release build of Syd Vocoder for Windows into dist\.
#
#   .\scripts\package.ps1 [-BuildDir build-windows] [-ManualPdf FILE]
#
# BuildDir defaults to "build-windows" (scripts\build-windows.ps1). The manual: with
# -ManualPdf (or the environment variable MANUAL_PDF) that file goes in as
# "Syd Vocoder Manual.pdf"; otherwise docs\manual.md goes in as Manual\manual.md with the
# images it links to.
#
# Writes dist\SydVocoder-VERSION-windows-x64.zip. The version is read from the project()
# line in CMakeLists.txt.
param(
    [string] $BuildDir = "build-windows",
    [string] $ManualPdf = $env:MANUAL_PDF
)

$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
$Root = (Get-Location).Path

$m = Select-String -Path CMakeLists.txt -Pattern '^project\(SydVocoder VERSION ([0-9][0-9.]*)'
if (-not $m) { throw "No version in CMakeLists.txt" }
$Version = $m.Matches[0].Groups[1].Value

$Plugin = Join-Path $BuildDir "SydVocoder_artefacts\Release\VST3\Syd Vocoder.vst3"
if (-not (Test-Path $Plugin)) { throw "$Plugin not found: build the Release configuration first" }

$Top = "SydVocoder-$Version"
$Stage = Join-Path $Root "dist\stage"
$Dest = Join-Path $Stage $Top
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
New-Item -ItemType Directory -Force $Dest | Out-Null

Copy-Item -Recurse $Plugin $Dest
Copy-Item LICENSE (Join-Path $Dest "LICENSE.txt")
Copy-Item assets\fonts\OFL.txt (Join-Path $Dest "FONTS-OFL.txt")
Copy-Item packaging\INSTALL-windows.txt (Join-Path $Dest "INSTALL.txt")

if ($ManualPdf) {
    Copy-Item $ManualPdf (Join-Path $Dest "Syd Vocoder Manual.pdf")
} else {
    $ManualDir = Join-Path $Dest "Manual"
    New-Item -ItemType Directory -Force $ManualDir | Out-Null
    Copy-Item docs\manual.md (Join-Path $ManualDir "manual.md")
    $images = Select-String -Path docs\manual.md -Pattern '\]\(([^)#: ]+\.(png|jpg|jpeg|gif|svg))\)' -AllMatches |
        ForEach-Object { $_.Matches } | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
    foreach ($img in $images) {
        $src = Join-Path "docs" $img
        if (-not (Test-Path $src)) { throw "manual image $src not found" }
        $dst = Join-Path $ManualDir $img
        New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
        Copy-Item $src $dst
    }
}

$Out = Join-Path $Root "dist\SydVocoder-$Version-windows-x64.zip"
if (Test-Path $Out) { Remove-Item -Force $Out }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($Dest, $Out, [System.IO.Compression.CompressionLevel]::Optimal, $true)
Remove-Item -Recurse -Force $Stage
Write-Host $Out

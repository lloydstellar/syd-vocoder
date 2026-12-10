# Builds Syd Vocoder (VST3, x64) on Windows, runs the core DSP tests and optionally
# installs and validates the plugin. See docs/building.md.
#
#   .\scripts\build-windows.ps1                 # build + tests
#   .\scripts\build-windows.ps1 -Install        # also copy to C:\Program Files\Common Files\VST3 (run as administrator)
#   .\scripts\build-windows.ps1 -Validate       # also run pluginval and the VST3 validator if they are on PATH
param(
    [ValidateSet("Release", "Debug")] [string] $Config = "Release",
    [switch] $Install,
    [switch] $Validate
)

$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")

$BuildDir = "build-windows"
$Plugin = Join-Path $BuildDir "SydVocoder_artefacts\$Config\VST3\Syd Vocoder.vst3"

# CMake picks the newest installed Visual Studio as generator.
cmake -S . -B $BuildDir -A x64
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

cmake --build $BuildDir --config $Config --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

ctest --test-dir $BuildDir -C $Config --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "Core DSP tests failed" }

Write-Host "Plugin: $Plugin"

if ($Install) {
    $Target = "C:\Program Files\Common Files\VST3"
    $Dest = Join-Path $Target "Syd Vocoder.vst3"
    if (Test-Path $Dest) { Remove-Item -Recurse -Force $Dest }
    Copy-Item -Recurse $Plugin $Target
    Write-Host "Installed to $Dest"
}

if ($Validate) {
    # no update check from test runs (github.com/lloydstellar/update-check)
    $env:LLOYDSTELLAR_NO_UPDATE_CHECK = "1"
    if (Get-Command pluginval.exe -ErrorAction SilentlyContinue) {
        pluginval.exe --strictness-level 10 --timeout-ms 120000 $Plugin
        if ($LASTEXITCODE -ne 0) { throw "pluginval failed" }
    } else {
        Write-Warning "pluginval.exe not on PATH, skipped (see docs/validation.md)"
    }
    if (Get-Command validator.exe -ErrorAction SilentlyContinue) {
        validator.exe -e $Plugin
        if ($LASTEXITCODE -ne 0) { throw "VST3 validator failed" }
    } else {
        Write-Warning "validator.exe (Steinberg VST3 validator) not on PATH, skipped (see docs/validation.md)"
    }
}

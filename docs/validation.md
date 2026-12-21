# Validation tools

Every release build must pass pluginval at strictness 10 for each format it ships, the Steinberg VST3 validator for the VST3 and auval for the Audio Unit. The release workflow runs pluginval and auval (docs/building.md, "Releases"); the VST3 validator runs by hand.

Set `LLOYDSTELLAR_NO_UPDATE_CHECK=1` for every validation and test run, so that they do not ask lloydstellar.nl for updates. `scripts/validate-linux.sh`, `scripts/build-windows.ps1 -Validate` and the workflows do this.

## pluginval

Download the release for your platform from https://github.com/Tracktion/pluginval/releases (tested: v1.0.4) and put the binary on PATH (`pluginval` on Linux and macOS, `pluginval.exe` on Windows). Run at strictness 10 on the VST3, the LV2 (Linux) and the Audio Unit (macOS). pluginval loads an Audio Unit only when it is installed in a Components folder.

## auval (macOS)

Apple's Audio Unit validator comes with macOS. Install `Syd Vocoder.component` (installer, or copy it to `~/Library/Audio/Plug-Ins/Components/` and run `killall -9 AudioComponentRegistrar`), then:

```
auval -v aumu Syd1 Lyst
```

## LV2 metadata (Linux)

`sord_validate` (from the sord package) checks the Turtle files of the LV2 bundle against the LV2 specifications in `/usr/lib/lv2`:

```
sord_validate $(find /usr/lib/lv2 -name '*.ttl') "build/SydVocoder_artefacts/Release/LV2/Syd Vocoder.lv2"/*.ttl
```

It reports errors in the metadata that JUCE 9.0.5 writes (parameters described with `lv2:portProperty`, the `Program` state property without a label). They come from JUCE, not from Syd Vocoder; pluginval loads the LV2 and passes it at strictness 10. This check is informational, not a release gate.

## Steinberg VST3 validator

Build it from the VST3 SDK (MIT licence). Only the submodules below are needed:

```
git clone --depth 1 https://github.com/steinbergmedia/vst3sdk.git
cd vst3sdk
git submodule update --init --depth 1 base cmake pluginterfaces public.sdk
cmake -B build -DCMAKE_BUILD_TYPE=Release -DSMTG_ENABLE_VSTGUI_SUPPORT=OFF -DSMTG_ADD_VSTGUI=OFF -DSMTG_ENABLE_VST3_PLUGIN_EXAMPLES=OFF -DSMTG_ENABLE_VST3_HOSTING_EXAMPLES=OFF -DSMTG_RUN_VST_VALIDATOR=OFF
cmake --build build --target validator --config Release
```

Linux and macOS: install `build/bin/Release/validator` on PATH as `vst3-validator` (for example `~/.local/bin/vst3-validator`). Windows: put `build\bin\Release\validator.exe` on PATH. Run with `-e` (extensive) on the `.vst3` bundle directory.

Do not pass the validator to pluginval with `--vst3validator`: pluginval 1.0.4 hands it the module file instead of the bundle directory and the current validator rejects that ("Invalid Module"). Run the two separately: `scripts/validate-linux.sh` on Linux (it also runs pluginval on the LV2), `.\scripts\build-windows.ps1 -Validate` on Windows, or by hand:

```
pluginval --strictness-level 10 --timeout-ms 120000 "build/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3"
vst3-validator -e "build/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3"
```

## Status

| Version | Platform | pluginval (strictness 10) | VST3 validator (-e) |
|---|---|---|---|
| 1.0.0 | Linux x64 (GCC 16) | passed | 537 of 537 passed |
| 1.1.0 | Linux x64 (GCC 16), VST3 | passed | 537 of 537 passed |
| 1.1.0 | Linux x64 (GCC 16), LV2 | passed | not applicable |
| 1.1.1 | Linux x64 (GCC 16), VST3 | passed | 537 of 537 passed |
| 1.1.1 | Linux x64 (GCC 16), LV2 | passed | not applicable |
| 1.1.2 | Linux x64 (GCC 16), VST3 | passed | 537 of 537 passed |
| 1.1.2 | Linux x64 (GCC 16), LV2 | passed | not applicable |
| 1.1.3 | Linux x64 (GCC 16), VST3 | passed | 537 of 537 passed |
| 1.1.3 | Linux x64 (GCC 16), LV2 | passed | not applicable |

The Audio Unit is validated by auval and pluginval in the release workflow on macOS.

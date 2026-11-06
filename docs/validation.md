# Validation tools

Every release build must pass both validators.

## pluginval

Download the release for your platform from https://github.com/Tracktion/pluginval/releases (tested: v1.0.4) and put the binary on PATH (`pluginval` on Linux and macOS, `pluginval.exe` on Windows). Run at strictness 10.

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

Do not pass the validator to pluginval with `--vst3validator`: pluginval 1.0.4 hands it the module file instead of the bundle directory and the current validator rejects that ("Invalid Module"). Run the two separately: `scripts/validate-linux.sh` on Linux, `.\scripts\build-windows.ps1 -Validate` on Windows, or by hand:

```
pluginval --strictness-level 10 --timeout-ms 120000 "build/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3"
vst3-validator -e "build/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3"
```

## Status

| Version | Platform | pluginval (strictness 10) | VST3 validator (-e) |
|---|---|---|---|
| 1.0.0 | Linux x64 (GCC 16) | passed | 537 of 537 passed |

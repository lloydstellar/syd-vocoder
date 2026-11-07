# Building Syd Vocoder

Syd Vocoder is a CMake project. You need:

- CMake 3.25 or newer and Git.
- A C++20 compiler: Visual Studio 2022 or newer on Windows, Xcode 12.4 or newer (or its command line tools) on macOS, GCC or Clang on Linux.
- Ninja is optional but makes builds on Linux and macOS faster.

JUCE 9.0.5 is downloaded by CMake (FetchContent) during the first configure, so the first configure needs internet access and takes a few minutes. JUCE is used under its AGPLv3 licence option.

The build makes the VST3 plugin and the tests. The plugin ends up in

    BUILD_DIR/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3

CMake options:

| Option | Default | Meaning |
|---|---|---|
| `SYD_BUILD_PLUGIN` | `ON` | `OFF` builds only the DSP core and its tests, without downloading JUCE. |
| `SYD_SANITIZE` | `OFF` | Builds with AddressSanitizer and UndefinedBehaviorSanitizer (GCC or Clang, use with `Debug` and `SYD_BUILD_PLUGIN=OFF`). |

## Linux

Packages on Debian and Ubuntu:

```sh
sudo apt install build-essential cmake git ninja-build pkg-config \
    libasound2-dev libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
    libxrandr-dev libxrender-dev libxi-dev
```

Other distributions need the same libraries (ALSA, FreeType, Fontconfig and the X11 development headers). The plugin does not use JUCE's web browser, CURL, JACK or OpenGL support, so their packages are not needed. JUCE's full list is in `docs/Linux Dependencies.md` of the JUCE source.

Build and test:

```sh
scripts/build-linux.sh            # Release; scripts/build-linux.sh Debug for a debug build
```

This configures into `build/`, builds the plugin and runs all tests. To install it for your user:

```sh
mkdir -p ~/.vst3 && cp -r "build/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3" ~/.vst3/
```

`scripts/test-sanitize.sh` builds the DSP core and its tests in `build-sanitize/` with the sanitizers and runs them.

## macOS

Install the Xcode command line tools (`xcode-select --install`) and CMake (for example `brew install cmake ninja`). A universal build for Apple silicon and Intel:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build
ctest --test-dir build --output-on-failure
```

Leave out `CMAKE_OSX_ARCHITECTURES` for a build for your own machine only. macOS 11 is the oldest system the release supports (JUCE 9 itself goes down to 10.11).

Install by copying `Syd Vocoder.vst3` to `~/Library/Audio/Plug-Ins/VST3/`. A local build is signed ad hoc by the linker and loads without further steps on the machine that built it.

## Windows

Install, if not present:

- Visual Studio 2022 or newer (Community or Build Tools) with the workload "Desktop development with C++".
- CMake 3.25 or newer (`winget install Kitware.CMake`), on PATH.
- Git (`winget install Git.Git`).
- Optional, for validation: pluginval and the Steinberg VST3 validator, see [validation.md](validation.md).

### Line endings

Git for Windows defaults to `core.autocrlf=true`, which checks text files out with CRLF line endings. The preset and test-case text files must keep LF: with CRLF, names are read with a trailing `\r` and `preset_tests` fails ("shipped preset has a render vector"). The presets are also embedded in the plugin, so a CRLF checkout can ship broken preset data.

`.gitattributes` forces LF for all text files. If `preset_tests` fails this way on an older checkout, run once in the repository root:

```powershell
git config core.autocrlf false
git rm -rq --cached .
git reset --hard HEAD
```

This discards uncommitted changes to tracked files. Check `git status` first. Then rebuild.

### Build

From the repository root, in PowerShell:

```powershell
.\scripts\build-windows.ps1
```

This configures into `build-windows\` with the newest installed Visual Studio, builds the Release VST3 and runs the tests. The plugin ends up in `build-windows\SydVocoder_artefacts\Release\VST3\Syd Vocoder.vst3`.

To install it, in an administrator PowerShell:

```powershell
.\scripts\build-windows.ps1 -Install
```

This copies the bundle to `C:\Program Files\Common Files\VST3\`, the folder Ableton Live and FL Studio scan. Rescan plugins in the DAW afterwards.

```powershell
.\scripts\build-windows.ps1 -Validate
```

runs pluginval (strictness 10) and the Steinberg validator (extensive mode) when they are on PATH.

## Tests

`ctest` runs the tests of the DSP core, the presets, the plugin and the editor. The core tests compare the C++ DSP against reference vectors in `tests/vectors`; every output word must match. The vectors are generated data: do not edit them by hand.

`render_test` also writes `syd_render_44k.wav` in the build directory: an offline render with a synthetic voice and chords. Listen to it if the plugin is silent in a DAW. If the file sounds right, the problem is the routing.

The targets `syd_chain_bench`, `syd_vocoder_bench`, `syd_carrier_bench` and `syd_voice_output_bench` are not tests: they print the CPU cost of the engine and its blocks. `syd_level_render` renders one preset offline (see `tools/level_render.cpp`).

## Trying it in a DAW

Syd Vocoder is an instrument. MIDI plays its internal carrier synth; the voice goes into its sidechain (left channel = the Nord's Input L, right channel = Input R; some presets mix both, so feed the voice on both channels).

- Ableton Live: put Syd Vocoder on a MIDI track, enable the plugin's sidechain and choose the audio track with the voice as source. Live delivers that audio on the plugin's main input bus, not on the aux "Sidechain" bus (which stays disabled); Syd Vocoder reads the voice from there. Restart Live after installing a new build.
- FL Studio (not tested): load Syd Vocoder as a generator. Route the mixer track with the microphone to Syd Vocoder's mixer track as a sidechain (right-click the send arrow, "Sidechain to this track"), then choose that sidechain as input in the plugin wrapper.

Play notes or chords and sing or speak. Presets without a VCA (BasicVocoder, Squares, unvoiced) keep droning after the keys are released; the vocoder lets them through only while you sing.

The DIAG button opens the diagnostics: sample rate, block size, MIDI events, per input bus whether it is enabled, its channel count and its level, the vocoder output level and the reported latency (Hardware Micro: 143 samples at 44.1 kHz, 147 at 48 kHz, 78 at 96 kHz; Hardware Off: 116, 108 and 0). The [manual](manual.md) describes the panel and the presets.

## Packages

`scripts/package.sh BUILD_DIR` (Linux and macOS) and `.\scripts\package.ps1 -BuildDir BUILD_DIR` (Windows) pack a Release build into `dist/`:

- `SydVocoder-VERSION-linux-x64.tar.gz`
- `SydVocoder-VERSION-macos-universal.zip` with the installer `Install Syd Vocoder.pkg` (the bundle is signed ad hoc with `codesign --force --deep -s -` first; macOS only, it needs `pkgbuild` and `productbuild` from Xcode)
- `SydVocoder-VERSION-windows-x64.zip`

The version comes from the `project()` line in `CMakeLists.txt`. Each package holds one folder `SydVocoder-VERSION/` with `Syd Vocoder.vst3`, `INSTALL.txt` (from `packaging/`), `LICENSE.txt`, `FONTS-OFL.txt` and the manual. With `--manual-pdf FILE` (`-ManualPdf FILE` on Windows, or the environment variable `MANUAL_PDF`) the manual goes in as a PDF; without it as `Manual/manual.md` with its images.

`scripts/build-manual.sh [OUT.pdf]` makes the PDF: `scripts/md2html.py` (Python standard library) turns `docs/manual.md` into an HTML page, and headless Chrome or Chromium prints it to A4.

## Releases

The workflow `.github/workflows/release.yml` builds, tests and packages Syd Vocoder on Windows, macOS (universal) and Linux, and builds the PDF manual. It runs when a tag `v*` is pushed, or by hand from the Actions tab (then it only uploads the packages as workflow artifacts).

To make a release:

1. Set the version in the `project()` line of `CMakeLists.txt` and in the README, and commit.
2. Tag and push:

   ```sh
   git tag v1.0.0
   git push origin v1.0.0
   ```

3. The workflow creates a GitHub release for the tag with the three packages attached.

The macOS package holds an installer, `Install Syd Vocoder.pkg` (`packaging/macos/`, built by `scripts/package.sh` with `pkgbuild` and `productbuild`), that puts the plugin in `/Library/Audio/Plug-Ins/VST3`. The bundle is signed ad hoc, the installer is not signed, and neither is notarized: users open the installer once through System Settings, Privacy & Security (see `packaging/INSTALL-macos.txt`). Files written by Installer carry no quarantine flag, so the plugin then loads without further steps. `scripts/check-macos-pkg.sh` checks the package in CI and, with passwordless sudo, installs it.

`.github/workflows/ci.yml` builds and tests on Linux for pull requests.

### GitLab

`.gitlab-ci.yml` runs the same builds on GitLab.com, for a private copy of the repository. A merge request or Build > Pipelines > Run pipeline builds and tests on Linux; the Windows build is a manual job (play button). A tag `v*` creates a GitLab release with the packages, stored in the project's package registry. In a tag pipeline the Windows job only runs when the CI/CD variable `WINDOWS_BUILDS` is `true`, and the macOS job only when `MACOS_BUILDS` is `true` (GitLab's hosted macOS runners are not available on every plan). Set them under Settings > CI/CD > Variables.

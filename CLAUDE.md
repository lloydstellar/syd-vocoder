# Syd Vocoder: notes for contributors and coding agents

Everything in this repository is in English: code, comments, UI text, presets, docs and commit messages.

## What this is

Syd Vocoder is a free, open-source (AGPLv3) vocoder plugin by Lloyd Stellar (VST3 on Windows, macOS and Linux, plus an Audio Unit on macOS and LV2 on Linux), inspired by the vocoder of the Clavia Nord Modular G1 and Nord Micro Modular. It is a JUCE 9.0.5 project built with CMake.

Fixed identifiers, never change them: product name "Syd Vocoder", company "Lloyd Stellar", VST3 manufacturer code `Lyst`, plugin code `Syd1`, bundle id `com.lloydstellar.sydvocoder`, Audio Unit `aumu Syd1 Lyst`, LV2 URI `https://lloydstellar.nl/plugins/syd-vocoder`, preset ids (they are stored in users' projects).

## Design rules

- A fixed signal chain, no modular engine.
- One engine only: 24-bit fixed-point arithmetic as on the DSP56303, including its side effects (for example the band 1 envelope that sticks after loud input and lets the carrier leak through at about -47 dB). No float or "clean" mode.
- Each DSP block in `src/core/` must match its reference vectors in `tests/vectors/` exactly (0 LSB). Do not "fix" rounding, truncation or saturation that the tests pin down.
- The tables in `src/core/*_tables.inc` are generated data: do not edit them by hand.
- The plugin is an instrument with a sidechain input. MIDI plays the internal carrier synth; the voice comes in through the sidechain (or the main input in hosts such as Ableton Live that deliver the sidechain there). The LV2 version has only the main input, because JUCE's LV2 wrapper enables every bus. The carrier is always internal.
- OUTPUT is a clean gain after the chain (default 0 dB, -24 to +24 dB) plus the preset's output trim. VOICES, INPUT, OUTPUT and the hardware settings are playing settings: a preset change keeps them.
- Interface: a preset browser with name and author, seven per-preset knobs plus Morph, fixed controls for INPUT (with clip LED), OUTPUT and VOICES, the hardware settings in the DIAG panel. See `docs/ui/layout.md`.
- The About screen, README and manual credit the Nord Modular openly and state that the project is not affiliated with Clavia DMI AB and that Nord and Nord Modular are trademarks of Clavia DMI AB. No Clavia logos.

## Update check

The shared module `lloydstellar/update-check` (MIT, its own repository, fetched by CMake at a fixed tag; read its `CLAUDE.md` and `README.md`). The id is `syd-vocoder`. The notice is on the left of the red band; ABOUT has the "Check for updates" switch. It starts only when the editor is on screen and never without a host (JUCE's LV2 build step creates an editor). Linux needs `NEEDS_CURL TRUE` and the libcurl headers; libcurl is loaded lazily and `scripts/package.sh` checks that no binary links it. The tests never start it; pluginval and the workflows set `LLOYDSTELLAR_NO_UPDATE_CHECK=1`. To build against a working copy: `-DFETCHCONTENT_SOURCE_DIR_LLOYDSTELLAR_UPDATE_CHECK=<path>`. After a release is on lloydstellar.nl, raise the version in `updates.json` on the website.

## Repository

The only remote is GitHub: `https://github.com/lloydstellar/syd-vocoder.git` (branch `main`). A temporary copy on GitLab existed in November 2026 and has been deleted; a clone whose `origin` still points to gitlab.com needs `git remote set-url origin https://github.com/lloydstellar/syd-vocoder.git`.

## Building and testing

- Linux: `scripts/build-linux.sh` builds the plugin and runs all tests. `scripts/test-sanitize.sh` runs the core tests in a Debug build with ASan and UBSan, without JUCE. `cmake -DSYD_BUILD_PLUGIN=OFF` builds only the core and its tests (no JUCE download).
- Windows: `scripts/build-windows.ps1` (`-Install`, `-Validate`). macOS and the details for all systems: `docs/building.md`.
- Validation: pluginval at strictness 10 for every format, the Steinberg VST3 validator in extensive mode and auval for the Audio Unit must pass (`scripts/validate-linux.sh`, `docs/validation.md`).
- Release archives: `scripts/package.sh` and `scripts/package.ps1`, run by `.github/workflows/release.yml` on a `v*` tag or by hand.
- Every change must keep `ctest` green on all three systems.

## Reference data

The test vectors in `tests/vectors/`, the tables in `src/core/*_tables.inc` and the preset files in `presets/` are produced by internal verification and conversion tooling that is not part of this repository. Treat them as fixed data. If a change seems to need new vectors, a changed table or a changed shipped preset, open an issue and describe the change instead of editing the data. The render hashes in `tests/vectors/presets/cases.txt` change whenever a shipped preset changes. The preset format is in `docs/presets.md`.

## Style

- C++20, the formatting of the surrounding code (JUCE style: a space before the parenthesis of a call, braces on their own line).
- No allocation, locks or logging on the audio thread.
- Comments say what the code does and why, in plain English.

## Writing

Short, concrete sentences. No em dashes or en dashes used as dashes. No filler or hype words ("seamless", "robust", "cutting-edge" and the like). This applies to UI text, docs, the README and commit messages. Do not invent numbers: a value that is not known is marked as not known.

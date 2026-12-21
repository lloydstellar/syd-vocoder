# Syd Vocoder

By Lloyd Stellar. Version 1.1.3.

A free, open-source vocoder plugin (VST3, Audio Unit and LV2) inspired by the classic vocoder of the Clavia Nord Modular G1 and Nord Micro Modular.

"Nord" is Swedish for north. "Syd" is south.

![Syd Vocoder](docs/ui/screenshot-v2@1x.png)

Syd Vocoder rebuilds the sound of the Nord Modular vocoder as closely as it can: a 16-band filter bank running at 24 kHz, its envelope followers, the high-frequency emphasis, and 24-bit fixed-point arithmetic as on the Motorola DSP56303 the original ran on. Around the vocoder sits a fixed chain with the modules the classic vocoder patches used: voice compressor, filters and EQ, gate, a carrier synth with noise, phaser and chorus. You play the carrier from a MIDI keyboard and sing into the sidechain. Pick a preset, then shape it with seven knobs and Morph, like a Nord with pre-programmed knobs.

## Features

- VST3 instrument for Windows, macOS and Linux, plus an Audio Unit on macOS and LV2 on Linux. MIDI plays the internal carrier synth; the voice comes in through the sidechain or the main input.
- The vocoder, carrier oscillators, envelopes and effects in 24-bit fixed point, each block checked by tests against reference vectors with 0 bits of difference.
- 21 presets based on Nord Modular vocoder patches of the late 1990s and a few of our own, each crediting its author. Levels are calibrated: at the default output, a loud and dynamic voice makes every preset peak between -6 and -3 dBTP.
- Seven knobs and a Morph knob per preset, with the Nord's knob and morph behaviour and its parameter glide. Morph follows aftertouch or the mod wheel where the patch says so.
- Up to 32 voices (16 in presets that run a vocoder per voice), with Nord-style voice allocation, drones and sustain pedal.
- Micro hardware mode: a model of the Micro Modular's 16-bit input converter (filter, clipping, noise) and 18-bit output converter. INPUT sets how hard you drive it.
- Resizable window, 75 to 200 %.
- Drag or scroll on the preset display to step through the presets quickly.
- A message on the panel explains the routing when no voice comes in, with the steps for Ableton Live.
- A notice on the panel when lloydstellar.nl has a newer version. It asks at most once a day, sends nothing about you and can be switched off in ABOUT ([details](https://github.com/lloydstellar/update-check)).

## Download

Ready-made builds for Windows (x64), macOS (Apple Silicon and Intel) and Linux (x64) are on the [releases page](../../releases). Each archive holds the plugin, the manual and an INSTALL.txt for that system. On macOS the plugin comes with an installer for the VST3 and the Audio Unit; it is not notarized by Apple, and INSTALL.txt shows how to open it the first time.

## Manual

The [manual](docs/manual.md) covers installing, routing the voice in Ableton Live and other hosts, every control on the panel, how the synth plays, the presets and troubleshooting.

## Building

You need CMake 3.25 or newer and a C++20 compiler. JUCE 9.0.5 and the [update check](https://github.com/lloydstellar/update-check) are downloaded during the first configure. On Linux, `scripts/build-linux.sh` builds the plugin and runs the tests. Windows, macOS and Linux are covered in [docs/building.md](docs/building.md), validation with pluginval, auval and the Steinberg VST3 validator in [docs/validation.md](docs/validation.md). The preset file format is in [docs/presets.md](docs/presets.md), the interface design in [docs/ui/](docs/ui/).

## Credits

Syd Vocoder is made by Lloyd Stellar: [lloydstellar.nl](https://lloydstellar.nl).

The presets are based on Nord Modular vocoder patches shared by their authors in the late 1990s and early 2000s: Roland Kuit and Kees van der Maarel, jsd, Skeleton, James J. Clark, Wan Kemper, krc, Tommi Lindell, Rob Hordijk, the Micro Modular factory bank by Clavia, and authors whose names were not in the patches. Each preset names its author. Deep Vocoder and Noise Choir are by Lloyd Stellar.

Built with [JUCE](https://juce.com) under its AGPLv3 licence option.

Syd Vocoder is an independent project. It is not affiliated with, endorsed by or connected to Clavia DMI AB. Nord, Nord Modular and Nord Micro Modular are trademarks of Clavia DMI AB.

## License

GNU Affero General Public License v3.0, see [LICENSE](LICENSE).

The interface embeds the fonts Noto Sans and Noto Sans Mono (Copyright 2022 The Noto Project Authors), subset to Latin, under the SIL Open Font License 1.1: see [assets/fonts/OFL.txt](assets/fonts/OFL.txt).

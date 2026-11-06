# Preset files

The presets are Nord Modular vocoder patches converted to raw Nord values for the fixed chain, plus a few of our own. Twenty-one ship in the plugin; the other files in `presets/` have `"shipped": false` and are kept because the tests parse and render them. The converter that writes these files from the original `.pch` patches is internal tooling and not part of this repository.

## Files

- `presets/<id>.json`: one file per preset, format `syd-preset 1`. The id is the file name and is stored in a project's plugin state, so it never changes once a preset has shipped.
- `presets/shipped.txt`: the presets the plugin embeds, in program order (Deep Vocoder first, then the others by name, case-insensitive). CMake embeds this list and the files it names as BinaryData (re-run CMake after changing it).

## Format

| Field | Meaning |
|---|---|
| `format` | `"syd-preset 1"` |
| `id` | file name without `.json` |
| `name`, `credit` | preset name and author (name only; "unknown author" when the patch named none) |
| `source` | the original patch: `file`, `format` (`"3.0"` or `"2.10"`), `patchName`, and for patches found in public archives `url` (and `sha256` of the downloaded file). Our own presets have `{"original": true}`. Not read by the plugin. |
| `notes` | the patch notes as their author wrote them, without e-mail addresses. Not read by the plugin. |
| `status` | `"exact"` when every module that affects the sound has an exact block in the chain, otherwise what is missing (`"needs ..."`) |
| `shipped` | true when the preset is listed in `shipped.txt` |
| `voices` | `file` (the voices the patch asked for), `micro` (what a Micro Modular plays), `default` (used by the render tests). The plugin keeps its own VOICES setting on a preset change. |
| `synthesis` | `"per voice"` (one vocoder per voice) or `"shared"` |
| `bandMapOrigin` | `"3.0"` or `"2.10"`: the patch format version the vocoder band map comes from |
| `carrier` | `"internal"` or `"sidechain"`: the carrier the original patch used. The plugin always plays the internal carrier; presets marked `"sidechain"` play a fallback synth block stored in the file. |
| `blocks` | list of `{"block", "modules", "fields"}`: the raw Nord values of each block of the chain under the `syd::Patch` field names (`src/core/patch.h`), with the Nord modules they came from. Fields not listed keep the `syd::Patch` defaults. Morph targets hold their base value. |
| `knobs` | seven entries `{"label", "nord", "value", "targets": [{"field", "min", "max"}]}`. `nord` is the patch's own knob assignment (for example `"K3: Vocoder1 / outgain"`) or `"added"`; `value` is the knob position 0..127 that gives the stored parameter value. |
| `morph` | `{"label", "nord", "value", "midi", "targets": [{"field", "range", "law", "min", "max"}]}`: morph group 1. Targets that move two fields together (coarse and fine detune, for example) also carry `pair`, `pairRange` or `partner`, `partnerRange`, `coarse`. `midi` is `"none"`, `"aftertouch"` or `"cc1"`. |
| `inputTrimDb`, `outputTrimDb` | level calibration: clean gains in dB added to INPUT and OUTPUT, outside the Nord chain. With OUTPUT at 0 dB a loud, dynamic voice makes every shipped preset peak between -6 and -3 dBTP. |
| `ignored`, `knobsNotShown` | notes on patch parts that do not affect the sound and on the patch's own knob assignments that did not get one of the seven knobs. Not read by the plugin. |

`src/core/preset.cpp` (`syd::parsePreset`) reads the file and refuses a bad one with a message.

## Knobs and Morph

A knob position k = 0..127 gives a parameter of range 0..max the value `((max + 1) k) >> 7`, as on the Nord. Morph moves each target by up to its `range` from the base value, after clamping the range to the room above or below the base. The `law` of a target says how: `step` and `tab1` in whole steps, `lin16` and `linpw` linearly between the 24-bit parameter words of the two ends, `tab32` along the level curve in 1/32 steps (`src/core/morph_tables.inc`). `makePatch()` in `src/core/preset.cpp` does this arithmetic. Aftertouch or the CC assigned to Morph set the same value as the Morph knob: the last one to change wins.

Every knob, Morph, aftertouch and CC change glides: the chain moves the changed parameter word towards its target in steps, 4096 times per second. A preset change writes every word at once.

## In the plugin

- The shipped presets are parsed once when the plugin starts and offered as host programs.
- A preset change (editor, host program change or state restore) sets the seven knobs and Morph to the preset's stored values and loads the patch at the start of the next audio block, with new random start phases.
- VOICES, INPUT, OUTPUT and the hardware settings in the DIAG panel are not part of a preset and stay on a preset change. VOICES is clamped to 16 in per-voice presets.
- The project state stores the preset id and every parameter value, so a project reloads to the same sound.

## Tests

`tests/preset_tests.cpp` (ctest `preset_tests`) parses every file in `presets/`, checks the knob and morph arithmetic, checks the presets that have a hand-written fixture in `tests/preset_fixtures.h` field by field, and renders every shipped preset with a fixed sequence of notes, knob moves, Morph and aftertouch. The rendered output must match the hashes in `tests/vectors/presets/cases.txt` exactly. A change to a shipped preset therefore changes its hash; the reference render that produced those hashes is internal tooling, so open an issue before changing a shipped preset.

#!/bin/sh
# Validates the built VST3 and LV2 with pluginval (strictness 10), and the VST3 with
# Steinberg's VST3 validator (extensive mode). Both must be on PATH: pluginval from
# github.com/Tracktion/pluginval releases, vst3-validator built from the VST3 SDK
# (see docs/validation.md).
#
# They run separately: pluginval 1.0.4 passes the .so path to the current VST3
# validator, which expects the bundle directory and reports "Invalid Module".
set -e
cd "$(dirname "$0")/.."
# no update check from test runs (github.com/lloydstellar/update-check)
export LLOYDSTELLAR_NO_UPDATE_CHECK=1
CONFIG=${1:-Release}
PLUGIN="build/SydVocoder_artefacts/$CONFIG/VST3/Syd Vocoder.vst3"
pluginval --strictness-level 10 --timeout-ms 120000 "$PLUGIN"
pluginval --strictness-level 10 --timeout-ms 120000 "build/SydVocoder_artefacts/$CONFIG/LV2/Syd Vocoder.lv2"
vst3-validator -e "$PLUGIN"
echo "Validation passed."

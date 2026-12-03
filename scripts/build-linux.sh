#!/bin/sh
# Builds Syd Vocoder (VST3 and LV2) and runs all tests on Linux.
#   scripts/build-linux.sh [Release|Debug]
set -e
cd "$(dirname "$0")/.."
CONFIG=${1:-Release}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE="$CONFIG"
cmake --build build
ctest --test-dir build --output-on-failure
echo "Plugins: build/SydVocoder_artefacts/$CONFIG/VST3/Syd Vocoder.vst3"
echo "         build/SydVocoder_artefacts/$CONFIG/LV2/Syd Vocoder.lv2"

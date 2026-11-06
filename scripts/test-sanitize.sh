#!/bin/sh
# Debug build of the core DSP and its tests with AddressSanitizer and
# UndefinedBehaviorSanitizer (no JUCE, no plugin), then runs the tests.
#   scripts/test-sanitize.sh
set -e
cd "$(dirname "$0")/.."
cmake -S . -B build-sanitize -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSYD_SANITIZE=ON -DSYD_BUILD_PLUGIN=OFF
cmake --build build-sanitize
ctest --test-dir build-sanitize --output-on-failure

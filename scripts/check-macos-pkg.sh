#!/bin/sh
# Checks the macOS package from scripts/package.sh: the zip holds the installer, the
# installer is native on both architectures and puts a universal, validly signed bundle in
# /Library/Audio/Plug-Ins/VST3. With passwordless sudo (a CI runner) it also installs the
# package and checks the installed bundle.
#
#   scripts/check-macos-pkg.sh dist/SydVocoder-VERSION-macos-universal.zip
set -eu
ZIP=$1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
ditto -x -k "$ZIP" "$TMP/zip"
PKG=$(find "$TMP/zip" -name "Install Syd Vocoder.pkg" | head -1)
[ -n "$PKG" ] || { echo "no installer in $ZIP" >&2; exit 1; }
ls "$TMP/zip"/*/

pkgutil --expand-full "$PKG" "$TMP/x"
grep -q 'hostArchitectures="arm64,x86_64"' "$TMP/x/Distribution" || { echo "installer not native on both architectures" >&2; exit 1; }
BUNDLE="$TMP/x/SydVocoder-vst3.pkg/Payload/Library/Audio/Plug-Ins/VST3/Syd Vocoder.vst3"
[ -d "$BUNDLE" ] || { echo "payload has no Library/Audio/Plug-Ins/VST3/Syd Vocoder.vst3" >&2; exit 1; }
lipo -archs "$BUNDLE/Contents/MacOS/Syd Vocoder"
codesign --verify --deep --strict "$BUNDLE"
if grep -q "<relocate>" "$TMP/x/SydVocoder-vst3.pkg/PackageInfo"; then
    echo "the bundle is relocatable" >&2; exit 1
fi

if sudo -n true 2>/dev/null; then
    sudo installer -pkg "$PKG" -target /
    DEST="/Library/Audio/Plug-Ins/VST3/Syd Vocoder.vst3"
    [ -d "$DEST" ] || { echo "not installed at $DEST" >&2; exit 1; }
    codesign --verify --deep --strict "$DEST"
    if xattr -r "$DEST" | grep -q com.apple.quarantine; then
        echo "installed bundle carries a quarantine flag" >&2; exit 1
    fi
    echo "installed and verified: $DEST"
else
    echo "no passwordless sudo: install test skipped"
fi
echo "package OK"

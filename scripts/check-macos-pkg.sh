#!/bin/sh
# Checks the macOS package from scripts/package.sh: the zip holds the installer, the
# installer is native on both architectures and puts a universal, validly signed VST3 in
# /Library/Audio/Plug-Ins/VST3 and Audio Unit in /Library/Audio/Plug-Ins/Components. With
# passwordless sudo (a CI runner) it also installs the package, checks the installed
# bundles and runs auval on the installed Audio Unit.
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

# check ID FOLDER BUNDLE: the component package ID holds a signed, universal, not
# relocatable BUNDLE in /Library/Audio/Plug-Ins/FOLDER.
check ()
{
    BUNDLE="$TMP/x/SydVocoder-$1.pkg/Payload/Library/Audio/Plug-Ins/$2/$3"
    [ -d "$BUNDLE" ] || { echo "payload of SydVocoder-$1.pkg has no Library/Audio/Plug-Ins/$2/$3" >&2; exit 1; }
    lipo -archs "$BUNDLE/Contents/MacOS/Syd Vocoder"
    codesign --verify --deep --strict "$BUNDLE"
    if grep -q "<relocate>" "$TMP/x/SydVocoder-$1.pkg/PackageInfo"; then
        echo "the bundle $3 is relocatable" >&2; exit 1
    fi
}
check vst3 VST3 "Syd Vocoder.vst3"
check au Components "Syd Vocoder.component"

if sudo -n true 2>/dev/null; then
    sudo installer -pkg "$PKG" -target /
    for DEST in "/Library/Audio/Plug-Ins/VST3/Syd Vocoder.vst3" "/Library/Audio/Plug-Ins/Components/Syd Vocoder.component"; do
        [ -d "$DEST" ] || { echo "not installed at $DEST" >&2; exit 1; }
        codesign --verify --deep --strict "$DEST"
        if xattr -r "$DEST" | grep -q com.apple.quarantine; then
            echo "installed bundle carries a quarantine flag" >&2; exit 1
        fi
        echo "installed and verified: $DEST"
    done
    killall -9 AudioComponentRegistrar 2>/dev/null || true
    auval -v aumu Syd1 Lyst
else
    echo "no passwordless sudo: install test and auval skipped"
fi
echo "package OK"

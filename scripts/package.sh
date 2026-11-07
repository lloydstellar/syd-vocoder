#!/bin/sh
# Packages a Release build of Syd Vocoder for Linux or macOS into dist/.
#
#   scripts/package.sh [BUILD_DIR] [--manual-pdf FILE]
#
# BUILD_DIR defaults to "build". The manual: with --manual-pdf (or the environment
# variable MANUAL_PDF) that file goes in as "Syd Vocoder Manual.pdf"; otherwise
# docs/manual.md goes in as Manual/manual.md with the images it links to.
#
# Linux: dist/SydVocoder-VERSION-linux-x64.tar.gz
# macOS: dist/SydVocoder-VERSION-macos-universal.zip with "Install Syd Vocoder.pkg", an
#        installer for /Library/Audio/Plug-Ins/VST3 (the bundle is ad-hoc signed first; a
#        build with only one architecture is named after that architecture)
#
# The version is read from the project() line in CMakeLists.txt.
set -eu
cd "$(dirname "$0")/.."

BUILD=build
PDF=${MANUAL_PDF:-}
while [ $# -gt 0 ]; do
    case $1 in
        --manual-pdf) PDF=$2; shift 2 ;;
        -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
        *) BUILD=$1; shift ;;
    esac
done

VERSION=$(sed -n 's/^project(SydVocoder VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$VERSION" ] || { echo "No version in CMakeLists.txt" >&2; exit 1; }

PLUGIN="$BUILD/SydVocoder_artefacts/Release/VST3/Syd Vocoder.vst3"
[ -d "$PLUGIN" ] || { echo "$PLUGIN not found: build the Release configuration first" >&2; exit 1; }

case $(uname -s) in
    Linux)
        OS=linux
        case $(uname -m) in
            x86_64) ARCH=x64 ;;
            aarch64) ARCH=arm64 ;;
            *) ARCH=$(uname -m) ;;
        esac ;;
    Darwin)
        OS=macos ;;
    *)
        echo "Unsupported system $(uname -s); on Windows use scripts/package.ps1" >&2; exit 1 ;;
esac

TOP="SydVocoder-$VERSION"
STAGE="dist/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/$TOP"
cp -R "$PLUGIN" "$STAGE/$TOP/"
cp LICENSE "$STAGE/$TOP/LICENSE.txt"
cp assets/fonts/OFL.txt "$STAGE/$TOP/FONTS-OFL.txt"
cp "packaging/INSTALL-$OS.txt" "$STAGE/$TOP/INSTALL.txt"

# The manual: the PDF when given, else the Markdown and the images it links to (relative
# paths under docs/, so the links keep working inside Manual/).
if [ -n "$PDF" ]; then
    cp "$PDF" "$STAGE/$TOP/Syd Vocoder Manual.pdf"
else
    mkdir -p "$STAGE/$TOP/Manual"
    cp docs/manual.md "$STAGE/$TOP/Manual/manual.md"
    { grep -oE '\]\([^)#: ]+\.(png|jpg|jpeg|gif|svg)\)' docs/manual.md | sed 's/^](//; s/)$//'
      grep -oE 'src="[^":]+\.(png|jpg|jpeg|gif|svg)"' docs/manual.md | sed 's/^src="//; s/"$//'; } | sort -u |
    while read -r img; do
        [ -f "docs/$img" ] || { echo "manual image docs/$img not found" >&2; exit 1; }
        mkdir -p "$STAGE/$TOP/Manual/$(dirname "$img")"
        cp "docs/$img" "$STAGE/$TOP/Manual/$img"
    done
fi

mkdir -p dist
if [ "$OS" = macos ]; then
    BIN="$STAGE/$TOP/Syd Vocoder.vst3/Contents/MacOS/Syd Vocoder"
    ARCHS=$(lipo -archs "$BIN")
    case " $ARCHS " in *" arm64 "*) HAS_ARM=1 ;; *) HAS_ARM=0 ;; esac
    case " $ARCHS " in *" x86_64 "*) HAS_X86=1 ;; *) HAS_X86=0 ;; esac
    if [ "$HAS_ARM$HAS_X86" = 11 ]; then
        ARCH=universal
    else
        ARCH=$(echo "$ARCHS" | tr ' ' '-'); echo "warning: not a universal binary ($ARCHS)" >&2
    fi
    xattr -cr "$STAGE/$TOP/Syd Vocoder.vst3" 2>/dev/null || true
    codesign --force --deep -s - "$STAGE/$TOP/Syd Vocoder.vst3"
    codesign --verify --deep --strict "$STAGE/$TOP/Syd Vocoder.vst3"

    # The installer: a component package that puts the bundle in /Library/Audio/Plug-Ins/VST3
    # (not relocatable, so Installer never moves it next to another copy it finds), wrapped
    # in a product archive with a welcome and a closing page. Files that Installer writes
    # carry no quarantine flag, so the plugin loads without a Terminal command.
    PKGTMP=$(mktemp -d)
    mkdir -p "$PKGTMP/root/Library/Audio/Plug-Ins/VST3" "$PKGTMP/packages" "$PKGTMP/resources"
    mv "$STAGE/$TOP/Syd Vocoder.vst3" "$PKGTMP/root/Library/Audio/Plug-Ins/VST3/"
    pkgbuild --analyze --root "$PKGTMP/root" "$PKGTMP/component.plist"
    # Every bundle pkgbuild lists gets BundleIsRelocatable false (the key may be missing).
    n=0
    while /usr/libexec/PlistBuddy -c "Print :$n" "$PKGTMP/component.plist" >/dev/null 2>&1; do
        /usr/libexec/PlistBuddy -c "Delete :$n:BundleIsRelocatable" "$PKGTMP/component.plist" 2>/dev/null || true
        /usr/libexec/PlistBuddy -c "Add :$n:BundleIsRelocatable bool false" "$PKGTMP/component.plist"
        n=$((n + 1))
    done
    pkgbuild --root "$PKGTMP/root" --component-plist "$PKGTMP/component.plist" \
        --identifier com.lloydstellar.sydvocoder.vst3 --version "$VERSION" --install-location / \
        --scripts packaging/macos/scripts "$PKGTMP/packages/SydVocoder-vst3.pkg"
    for f in packaging/macos/resources/*; do
        sed "s/@VERSION@/$VERSION/g" "$f" > "$PKGTMP/resources/$(basename "$f")"
    done
    sed "s/@VERSION@/$VERSION/g" packaging/macos/distribution.xml > "$PKGTMP/distribution.xml"
    productbuild --distribution "$PKGTMP/distribution.xml" --resources "$PKGTMP/resources" \
        --package-path "$PKGTMP/packages" "$STAGE/$TOP/Install Syd Vocoder.pkg"
    rm -rf "$PKGTMP"

    OUT="dist/SydVocoder-$VERSION-$OS-$ARCH.zip"
    rm -f "$OUT"
    (cd "$STAGE" && ditto -c -k --sequesterRsrc --keepParent "$TOP" "../$(basename "$OUT")")
else
    OUT="dist/SydVocoder-$VERSION-$OS-$ARCH.tar.gz"
    rm -f "$OUT"
    tar -C "$STAGE" --owner=0 --group=0 -czf "$OUT" "$TOP"
fi
rm -rf "$STAGE"
echo "$OUT"

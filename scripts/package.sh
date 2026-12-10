#!/bin/sh
# Packages a Release build of Syd Vocoder for Linux or macOS into dist/.
#
#   scripts/package.sh [BUILD_DIR] [--manual-pdf FILE]
#
# BUILD_DIR defaults to "build". The manual: with --manual-pdf (or the environment
# variable MANUAL_PDF) that file goes in as "Syd Vocoder Manual.pdf"; otherwise
# docs/manual.md goes in as Manual/manual.md with the images it links to.
#
# Linux: dist/SydVocoder-VERSION-linux-x64.tar.gz with the VST3 and the LV2 bundle
# macOS: dist/SydVocoder-VERSION-macos-universal.zip with "Install Syd Vocoder.pkg", an
#        installer for the VST3 in /Library/Audio/Plug-Ins/VST3 and the Audio Unit in
#        /Library/Audio/Plug-Ins/Components (the bundles are ad-hoc signed first; a build
#        with only one architecture is named after that architecture)
#
# The version is read from the project() line in CMakeLists.txt.
set -eu
cd "$(dirname "$0")/.."

BUILD=build
PDF=${MANUAL_PDF:-}
while [ $# -gt 0 ]; do
    case $1 in
        --manual-pdf) PDF=$2; shift 2 ;;
        -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
        *) BUILD=$1; shift ;;
    esac
done

VERSION=$(sed -n 's/^project(SydVocoder VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$VERSION" ] || { echo "No version in CMakeLists.txt" >&2; exit 1; }

ARTEFACTS="$BUILD/SydVocoder_artefacts/Release"
case $(uname -s) in
    Linux)
        OS=linux
        PLUGINS="VST3/Syd Vocoder.vst3:LV2/Syd Vocoder.lv2"
        case $(uname -m) in
            x86_64) ARCH=x64 ;;
            aarch64) ARCH=arm64 ;;
            *) ARCH=$(uname -m) ;;
        esac ;;
    Darwin)
        OS=macos
        PLUGINS="VST3/Syd Vocoder.vst3:AU/Syd Vocoder.component" ;;
    *)
        echo "Unsupported system $(uname -s); on Windows use scripts/package.ps1" >&2; exit 1 ;;
esac

TOP="SydVocoder-$VERSION"
STAGE="dist/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/$TOP"
OLDIFS=$IFS; IFS=:
for p in $PLUGINS; do
    [ -d "$ARTEFACTS/$p" ] || { echo "$ARTEFACTS/$p not found: build the Release configuration first" >&2; exit 1; }
    cp -R "$ARTEFACTS/$p" "$STAGE/$TOP/"
done
IFS=$OLDIFS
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
    for b in "Syd Vocoder.vst3" "Syd Vocoder.component"; do
        xattr -cr "$STAGE/$TOP/$b" 2>/dev/null || true
        codesign --force --deep -s - "$STAGE/$TOP/$b"
        codesign --verify --deep --strict "$STAGE/$TOP/$b"
    done

    # The installer: one component package per format, each putting its bundle in the
    # system folder for that format (not relocatable, so Installer never moves it next to
    # another copy it finds), wrapped in a product archive with a welcome and a closing
    # page. Files that Installer writes carry no quarantine flag, so the plugin loads
    # without a Terminal command.
    PKGTMP=$(mktemp -d)
    mkdir -p "$PKGTMP/packages" "$PKGTMP/resources"
    component () # component ID FOLDER BUNDLE
    {
        root="$PKGTMP/root-$1"
        mkdir -p "$root/Library/Audio/Plug-Ins/$2"
        mv "$STAGE/$TOP/$3" "$root/Library/Audio/Plug-Ins/$2/"
        pkgbuild --analyze --root "$root" "$PKGTMP/$1.plist"
        # Every bundle pkgbuild lists gets BundleIsRelocatable false (the key may be missing).
        n=0
        while /usr/libexec/PlistBuddy -c "Print :$n" "$PKGTMP/$1.plist" >/dev/null 2>&1; do
            /usr/libexec/PlistBuddy -c "Delete :$n:BundleIsRelocatable" "$PKGTMP/$1.plist" 2>/dev/null || true
            /usr/libexec/PlistBuddy -c "Add :$n:BundleIsRelocatable bool false" "$PKGTMP/$1.plist"
            n=$((n + 1))
        done
        pkgbuild --root "$root" --component-plist "$PKGTMP/$1.plist" \
            --identifier "com.lloydstellar.sydvocoder.$1" --version "$VERSION" --install-location / \
            --scripts "packaging/macos/scripts/$1" "$PKGTMP/packages/SydVocoder-$1.pkg"
    }
    component vst3 VST3 "Syd Vocoder.vst3"
    component au Components "Syd Vocoder.component"
    for f in packaging/macos/resources/*; do
        sed "s/@VERSION@/$VERSION/g" "$f" > "$PKGTMP/resources/$(basename "$f")"
    done
    sed "s/@VERSION@/$VERSION/g" packaging/macos/distribution.xml > "$PKGTMP/distribution.xml"
    productbuild --distribution "$PKGTMP/distribution.xml" --resources "$PKGTMP/resources" \
        --package-path "$PKGTMP/packages" "$STAGE/$TOP/Install Syd Vocoder.pkg"
    rm -rf "$PKGTMP"

    # The update check connects to lloydstellar.nl: Logic runs Audio Units in a sandbox
    # on Apple Silicon, so the Audio Unit must declare network.client (JUCE adds it).
    /usr/libexec/PlistBuddy -c "Print :AudioComponents:0:resourceUsage:network.client" \
        "$ARTEFACTS/AU/Syd Vocoder.component/Contents/Info.plist" | grep -q true ||
        { echo "the Audio Unit does not declare network.client" >&2; exit 1; }

    OUT="dist/SydVocoder-$VERSION-$OS-$ARCH.zip"
    rm -f "$OUT"
    (cd "$STAGE" && ditto -c -k --sequesterRsrc --keepParent "$TOP" "../$(basename "$OUT")")
else
    # The update check loads libcurl only when it runs: the plugin must not need it to load.
    if find "$STAGE/$TOP" -name "*.so" -exec readelf -d {} + | grep -q "NEEDED.*libcurl"; then
        echo "a plugin binary links libcurl" >&2; exit 1
    fi
    OUT="dist/SydVocoder-$VERSION-$OS-$ARCH.tar.gz"
    rm -f "$OUT"
    tar -C "$STAGE" --owner=0 --group=0 -czf "$OUT" "$TOP"
fi
rm -rf "$STAGE"
echo "$OUT"

#!/bin/bash
# Make the macOS installer after ./build.sh: Installer/Output/AtiNAMatiC-Random-<version>-macOS-Installer.pkg
# App, VST3, AU and CLAP as separate choices (Customize), plus the notices in
# /Library/Application Support/ATIJ STUDIO/AtiNAMatiC-Random.
# Not code-signed (free release): bundles are ad-hoc signed so Apple Silicon
# runs them; users open the .pkg via System Settings > Privacy & Security.
#   ./build.sh && ./package-mac.sh

set -e
set -o pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

VERSION=$(sed -n 's/^project(AtiNAMatiCRandom VERSION \([0-9.]*\)[ )].*/\1/p' CMakeLists.txt)
ARTS="$SCRIPT_DIR/build/AtiNAMatiCRandom_artefacts/Release"
OUT="$SCRIPT_DIR/Installer/Output"
PKG="$OUT/AtiNAMatiC-Random-$VERSION-macOS-Installer.pkg"
ID=com.ati.atinamaticrandom
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

APP="$ARTS/Standalone/A-Random.app"
VST3="$ARTS/VST3/AtiNAMatiC-Random.vst3"
AU="$ARTS/AU/AtiNAMatiC-Random.component"
CLAP="$ARTS/CLAP/AtiNAMatiC-Random.clap"
for f in "$APP" "$VST3" "$AU" "$CLAP"; do
    [ -e "$f" ] || { echo "missing $f - run ./build.sh first"; exit 1; }
done

# One package per bundle; never relocated to a copy found elsewhere on the disk
component() {   # name, bundle, install folder
    local root="$WORK/root-$1"
    mkdir -p "$root"
    cp -R "$2" "$root/"
    local copy="$root/$(basename "$2")"
    xattr -cr "$copy"
    codesign --force --deep --sign - "$copy"
    pkgbuild --analyze --root "$root" "$WORK/$1.plist" > /dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$1.plist"
    pkgbuild --root "$root" --component-plist "$WORK/$1.plist" --identifier "$ID.$1" \
             --version "$VERSION" --install-location "$3" "$WORK/pkgs/$1.pkg" > /dev/null
}
mkdir -p "$WORK/pkgs" "$OUT"
component app  "$APP"  /Applications
component vst3 "$VST3" /Library/Audio/Plug-Ins/VST3
component au   "$AU"   /Library/Audio/Plug-Ins/Components
component clap "$CLAP" /Library/Audio/Plug-Ins/CLAP

# Notices and licences
DATA="$WORK/root-data/notices"
mkdir -p "$DATA"
cp THIRD-PARTY-NOTICES.md "$DATA/THIRD-PARTY-NOTICES.txt"
cp LICENSE "$DATA/LICENSE-GPLv3.txt"
cp ThirdParty/NAMCore/LICENSE "$DATA/NAMCore-LICENSE.txt"
cp ThirdParty/RTNeural/LICENSE "$DATA/RTNeural-LICENSE.txt"
for f in COPYING.MPL2 COPYING.BSD COPYING.APACHE COPYING.MINPACK COPYING.README; do
    cp "ThirdParty/eigen/$f" "$DATA/eigen-$f.txt"
done
pkgbuild --root "$WORK/root-data" --identifier "$ID.data" --version "$VERSION" \
         --install-location "/Library/Application Support/ATIJ STUDIO/AtiNAMatiC-Random" "$WORK/pkgs/data.pkg" > /dev/null

cat > "$WORK/dist.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>AtiNAMatiC-Random $VERSION</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <choices-outline>
        <line choice="app"/>
        <line choice="vst3"/>
        <line choice="au"/>
        <line choice="clap"/>
        <line choice="data"/>
    </choices-outline>
    <choice id="app" title="Standalone app" description="A-Random in Applications">
        <pkg-ref id="$ID.app"/>
    </choice>
    <choice id="vst3" title="VST3 plug-in" description="/Library/Audio/Plug-Ins/VST3">
        <pkg-ref id="$ID.vst3"/>
    </choice>
    <choice id="au" title="Audio Unit (Logic, GarageBand)" description="/Library/Audio/Plug-Ins/Components">
        <pkg-ref id="$ID.au"/>
    </choice>
    <choice id="clap" title="CLAP plug-in" description="/Library/Audio/Plug-Ins/CLAP">
        <pkg-ref id="$ID.clap"/>
    </choice>
    <choice id="data" title="Licences (required)" description="Third-party notices" enabled="false">
        <pkg-ref id="$ID.data"/>
    </choice>
    <pkg-ref id="$ID.app">app.pkg</pkg-ref>
    <pkg-ref id="$ID.vst3">vst3.pkg</pkg-ref>
    <pkg-ref id="$ID.au">au.pkg</pkg-ref>
    <pkg-ref id="$ID.clap">clap.pkg</pkg-ref>
    <pkg-ref id="$ID.data">data.pkg</pkg-ref>
</installer-gui-script>
XML

rm -f "$PKG"
productbuild --distribution "$WORK/dist.xml" --package-path "$WORK/pkgs" "$PKG"
echo ""
echo "PACKAGE OK: $PKG ($(du -h "$PKG" | cut -f1))"

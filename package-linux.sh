#!/bin/bash
# Make the Linux release archive after a CMake Release build in build/:
#   Installer/Output/AtiNAMatiC-Random-<version>-Linux-<arch>.tar.gz
# App, VST3, CLAP, the notices, and install.sh
# (Installer/linux/install.sh: per user, --system, --all, --uninstall).
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && ./package-linux.sh
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

VERSION=$(sed -n 's/^project(AtiNAMatiCRandom VERSION \([0-9.]*\)[ )].*/\1/p' CMakeLists.txt)
ARCH=$(uname -m)
ARTS=build/AtiNAMatiCRandom_artefacts/Release
[ -d "$ARTS" ] || ARTS=build/AtiNAMatiCRandom_artefacts
NAME=AtiNAMatiC-Random-$VERSION-Linux-$ARCH
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
OUT="$SCRIPT_DIR/Installer/Output"
D="$STAGE/$NAME"
mkdir -p "$OUT" "$D/notices"

for f in "$ARTS/Standalone/A-Random" "$ARTS/VST3/AtiNAMatiC-Random.vst3" "$ARTS/CLAP/AtiNAMatiC-Random.clap"; do
    [ -e "$f" ] || { echo "missing $f"; exit 1; }
done

cp "$ARTS/Standalone/A-Random" "$D/atinamatic-random"
cp -R "$ARTS/VST3/AtiNAMatiC-Random.vst3" "$D/"
cp "$ARTS/CLAP/AtiNAMatiC-Random.clap" "$D/"
strip "$D/atinamatic-random" "$D/AtiNAMatiC-Random.clap" "$D"/"AtiNAMatiC-Random.vst3"/Contents/*/"AtiNAMatiC-Random.so" 2>/dev/null || true
cp Resources/Random.png "$D/atinamatic-random.png"
cp Installer/linux/install.sh "$D/" && chmod 755 "$D/install.sh"
cp THIRD-PARTY-NOTICES.md "$D/notices/THIRD-PARTY-NOTICES.txt"
cp LICENSE "$D/notices/LICENSE-GPLv3.txt"
cp ThirdParty/NAMCore/LICENSE "$D/notices/NAMCore-LICENSE.txt"
cp ThirdParty/RTNeural/LICENSE "$D/notices/RTNeural-LICENSE.txt"
for f in COPYING.MPL2 COPYING.BSD COPYING.APACHE COPYING.MINPACK COPYING.README; do
    cp "ThirdParty/eigen/$f" "$D/notices/eigen-$f.txt"
done
cat > "$D/README.txt" <<TXT
AtiNAMatiC-Random $VERSION for Linux ($ARCH) - free one-click amp + FX rig randomizer.

  ./install.sh                 asks which formats to install, for this user
  ./install.sh --all           everything, no questions
  sudo ./install.sh --system   for all users
  ./install.sh --uninstall     removes it

Needs a 64-bit desktop Linux (Ubuntu 22.04 / Debian 12 or newer). Online Random
(TONE3000) uses libcurl (installed on almost every desktop; else: sudo apt install libcurl4).
https://atij666studio.github.io/atijstudio/plugins/atinamatic-random/
TXT

tar -C "$STAGE" -czf "$OUT/$NAME.tar.gz" "$NAME"
echo "PACKAGE OK: $OUT/$NAME.tar.gz ($(du -h "$OUT/$NAME.tar.gz" | cut -f1))"

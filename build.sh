#!/bin/bash
# Build AtiNAMatiC-Random on macOS (universal: VST3 + AU + CLAP + Standalone) or Linux (VST3 + CLAP + Standalone).
#   ./build.sh            incremental build
#   ./build.sh --clean    wipe build/ first
# Then ./package-mac.sh or ./package-linux.sh makes the release file in Installer/Output.
set -e
set -o pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"
for arg in "$@"; do [ "$arg" = "--clean" ] && rm -rf build; done

JOBS=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
EXTRA=()
[ "$(uname)" = "Darwin" ] && EXTRA=(-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64")
[ -n "$JUCE_PATH" ] && EXTRA+=(-DJUCE_PATH="$JUCE_PATH")

echo "==> Configuring..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -Wno-dev "${EXTRA[@]}"
echo "==> Building Release ($JOBS jobs)..."
cmake --build build --config Release -j"$JOBS"
echo ""
echo "BUILD OK: build/AtiNAMatiCRandom_artefacts/Release"

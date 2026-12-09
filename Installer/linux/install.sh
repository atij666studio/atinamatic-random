#!/bin/bash
# AtiNAMatiC-Random - Linux installer (from the release archive)
#   ./install.sh              asks which formats to install, for this user
#   ./install.sh --all        everything, no questions
#   ./install.sh --system     for all users (run with sudo)
#   ./install.sh --uninstall  removes it (add --system for an all-users install)
set -e
cd "$(dirname "$0")"

ALL=0; SYSTEM=0; UNINSTALL=0
for a in "$@"; do
    case "$a" in
        --all) ALL=1 ;;
        --system) SYSTEM=1 ;;
        --uninstall) UNINSTALL=1 ;;
        -h|--help) sed -n '2,6p' "$0"; exit 0 ;;
        *) echo "unknown option: $a"; exit 2 ;;
    esac
done

if [ $SYSTEM = 1 ]; then
    [ "$(id -u)" = 0 ] || { echo "--system needs root: sudo ./install.sh --system"; exit 1; }
    BIN=/usr/local/bin; VST3=/usr/local/lib/vst3; CLAP=/usr/local/lib/clap
    DOC=/usr/local/share/doc/atinamatic-random; APPS=/usr/local/share/applications; ICONS=/usr/local/share/icons/hicolor/256x256/apps
else
    BIN=$HOME/.local/bin; VST3=$HOME/.vst3; CLAP=$HOME/.clap
    DOC=$HOME/.local/share/doc/atinamatic-random; APPS=$HOME/.local/share/applications; ICONS=$HOME/.local/share/icons/hicolor/256x256/apps
fi

if [ $UNINSTALL = 1 ]; then
    rm -rf "$BIN/atinamatic-random" "$VST3/AtiNAMatiC-Random.vst3" "$CLAP/AtiNAMatiC-Random.clap" \
           "$APPS/atinamatic-random.desktop" "$ICONS/atinamatic-random.png" "$DOC"
    echo "AtiNAMatiC-Random removed (your favourites and TONE3000 downloads in ~/.config/AtiNAMatiC-Random are kept)."
    exit 0
fi

ask() {   # question -> 0 for yes
    [ $ALL = 1 ] && return 0
    read -r -p "$1 [Y/n] " r
    case "$r" in [nN]*) return 1 ;; *) return 0 ;; esac
}

installed=()
if ask "Install the standalone app?"; then
    mkdir -p "$BIN" "$APPS" "$ICONS"
    install -m 755 atinamatic-random "$BIN/atinamatic-random"
    install -m 644 atinamatic-random.png "$ICONS/atinamatic-random.png"
    cat > "$APPS/atinamatic-random.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=AtiNAMatiC-Random
Comment=One-click amp + FX rig randomizer
Exec=$BIN/atinamatic-random
Icon=atinamatic-random
Categories=AudioVideo;Audio;
DESKTOP
    installed+=("app: $BIN/atinamatic-random")
fi
if ask "Install the VST3 plug-in?"; then
    mkdir -p "$VST3"
    rm -rf "$VST3/AtiNAMatiC-Random.vst3"
    cp -R "AtiNAMatiC-Random.vst3" "$VST3/"
    installed+=("VST3: $VST3")
fi
if ask "Install the CLAP plug-in?"; then
    mkdir -p "$CLAP"
    install -m 755 "AtiNAMatiC-Random.clap" "$CLAP/AtiNAMatiC-Random.clap"
    installed+=("CLAP: $CLAP")
fi

mkdir -p "$DOC"
cp -R notices/. "$DOC/"
installed+=("licences: $DOC")

echo ""
echo "AtiNAMatiC-Random installed:"
printf '  %s\n' "${installed[@]}"
[ $SYSTEM = 0 ] && case ":$PATH:" in *":$BIN:"*) ;; *) echo "  (add $BIN to your PATH to start it with atinamatic-random)";; esac
echo "Rescan plug-ins in your DAW."

#!/bin/sh
# Installs Mood Music for the current user (no root needed). Run: ./install.sh   Remove: ./install.sh --uninstall
set -e
cd "$(dirname "$0")"
BIN="$HOME/.local/bin"; APPS="$HOME/.local/share/applications"; ICONS="$HOME/.local/share/icons/hicolor/256x256/apps"
if [ "$1" = "--uninstall" ]; then
    rm -f "$BIN/moodmusic" "$APPS/moodmusic.desktop" "$ICONS/moodmusic.png"
    echo "Mood Music removed. Your settings are kept in ~/.config/moodmusic (delete that folder to remove them too)."
    exit 0
fi
missing=""
for lib in libSDL2-2.0.so.0 libcairo.so.2 libfontconfig.so.1; do
    ldconfig -p 2>/dev/null | grep -q "$lib" || missing="$missing $lib"
done
if [ -n "$missing" ]; then
    echo "Mood Music needs these libraries:$missing"
    echo "  Ubuntu/Debian/Mint:  sudo apt install libsdl2-2.0-0 libcairo2 libfontconfig1"
    echo "  Fedora:              sudo dnf install SDL2 cairo fontconfig"
    echo "  Arch/Manjaro:        sudo pacman -S sdl2 cairo fontconfig"
    echo "  openSUSE:            sudo zypper install libSDL2-2_0-0 libcairo2 fontconfig"
    exit 1
fi
mkdir -p "$BIN" "$APPS" "$ICONS"
install -m 755 moodmusic "$BIN/moodmusic"
install -m 644 moodmusic.png "$ICONS/moodmusic.png"
sed "s|^Exec=.*|Exec=$BIN/moodmusic|" moodmusic.desktop > "$APPS/moodmusic.desktop"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$APPS" >/dev/null 2>&1 || true
command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -q "$HOME/.local/share/icons/hicolor" >/dev/null 2>&1 || true
echo "Mood Music is installed. Find it in your app menu, or run: moodmusic"
command -v zenity >/dev/null 2>&1 || command -v kdialog >/dev/null 2>&1 || echo "Tip: install zenity (or kdialog on KDE) to pick background images and import themes."

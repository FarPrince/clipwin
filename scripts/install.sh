#!/usr/bin/env bash
# Builds and installs ClipWin to ~/.local and enables its KWin script.
# Does not start the app: it starts on the shortcut or at the next login.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
prefix="$HOME/.local"

cmake -S "$root" -B "$root/build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$prefix"
cmake --build "$root/build"
cmake --install "$root/build"
# KWin reads the paste permission from the desktop file through this cache.
kbuildsycoca6 >/dev/null 2>&1 || true
# Stop the old copy so the next shortcut press starts the new build.
pkill -x clipwin || true

mkdir -p "$HOME/.config/autostart"
cp "$root/build/org.kde.clipwin.desktop" "$HOME/.config/autostart/org.kde.clipwin.desktop"

if kpackagetool6 --type KWin/Script --show clipwin >/dev/null 2>&1; then
    kpackagetool6 --type KWin/Script --upgrade "$root/kwin/clipwin"
else
    kpackagetool6 --type KWin/Script --install "$root/kwin/clipwin"
fi
kwriteconfig6 --file kwinrc --group Plugins --key clipwinEnabled true
qdbus-qt6 org.kde.KWin /KWin reconfigure
# A script that's already loaded keeps running its old code otherwise.
qdbus-qt6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript clipwin >/dev/null
qdbus-qt6 org.kde.KWin /Scripting org.kde.kwin.Scripting.start # Loads newly enabled scripts.
# The session bus doesn't notice new service files by itself.
gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.ReloadConfig >/dev/null

echo "Installed. Press Meta+Shift+V to open ClipWin."

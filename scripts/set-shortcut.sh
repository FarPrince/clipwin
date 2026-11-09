#!/usr/bin/env bash
# Moves the ClipWin shortcut, and frees or restores Klipper's Meta+V.
#
#   set-shortcut.sh meta-v         ClipWin takes Meta+V from Klipper
#   set-shortcut.sh meta-shift-v   ClipWin on Meta+Shift+V, Klipper back on Meta+V
#   set-shortcut.sh status         Print both bindings
set -euo pipefail

# kglobalaccel runs inside KWin here, so editing kglobalshortcutsrc wouldn't
# take effect until KWin restarted. Its D-Bus API applies changes immediately.
readonly META_V="[([268435542],)]"            # Qt::META | Qt::Key_V
readonly META_SHIFT_V="[([301989974],)]"      # Qt::META | Qt::SHIFT | Qt::Key_V
readonly NO_KEYS="@a(ai) []"
readonly POPUP="['kwin', 'ClipWin', 'KWin', 'ClipWin: open']"
readonly KLIPPER="['plasmashell', 'show-on-mouse-pos', 'plasmashell', 'Show Clipboard Items at Mouse Position']"

call() {
    gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel \
        --method "org.kde.KGlobalAccel.$1" "${@:2}"
}

case "${1:-}" in
    meta-v)
        call setForeignShortcutKeys "$KLIPPER" "$NO_KEYS"
        call setForeignShortcutKeys "$POPUP" "$META_V"
        ;;
    meta-shift-v)
        call setForeignShortcutKeys "$POPUP" "$META_SHIFT_V"
        call setForeignShortcutKeys "$KLIPPER" "$META_V"
        ;;
    status)
        echo "ClipWin: $(call shortcutKeys "$POPUP")"
        echo "Klipper:    $(call shortcutKeys "$KLIPPER")"
        ;;
    *)
        sed -n '2,6p' "$0" >&2
        exit 2
        ;;
esac

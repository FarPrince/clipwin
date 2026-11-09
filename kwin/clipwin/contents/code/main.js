// KWin is the only component that knows both the cursor position and the
// active window on Wayland, so it owns the shortcut and tells the app both.
let opened = false; // A D-Bus call starts ClipWin, so focus changes wait for the shortcut.

registerShortcut("ClipWin", "ClipWin: open", "Meta+Shift+V", function () {
    const cursor = workspace.cursorPos;
    const active = workspace.activeWindow;
    opened = true;
    callDBus("org.kde.clipwin", "/ClipWin", "org.kde.clipwin", "Show",
             Math.round(cursor.x) | 0,
             Math.round(cursor.y) | 0,
             active ? String(active.resourceClass) : "",
             active ? String(active.internalId) : "");
});

// Lets the app check that focus went back before it sends the paste keystroke.
workspace.windowActivated.connect(function (window) {
    if (opened) {
        callDBus("org.kde.clipwin", "/ClipWin", "org.kde.clipwin", "WindowActivated",
                 window ? String(window.internalId) : "");
    }
});

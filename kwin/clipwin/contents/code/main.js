// KWin is the only component that knows both the cursor position and the
// active window on Wayland, so it owns the shortcut and tells the app both.
registerShortcut("ClipWin", "ClipWin: open", "Meta+Shift+V", function () {
    const cursor = workspace.cursorPos;
    const active = workspace.activeWindow;
    callDBus("org.kde.clipwin", "/ClipWin", "org.kde.clipwin", "Show",
             Math.round(cursor.x) | 0,
             Math.round(cursor.y) | 0,
             active ? String(active.resourceClass) : "");
});

# ClipWin

A Win+V style clipboard, emoji and symbol popup for KDE Plasma 6 on Wayland. C++20, Qt 6 Quick with static QML modules, and a LayerShellQt overlay window.

## Rules for working here

- **Never show the app on the user's screen.** Don't launch it or run anything that opens a window in the real session. Test offscreen. When a change needs a real desktop, tell the user to press the shortcut themselves.
- **Never send real keystrokes into the user's session,** and don't display or print their real clipboard history. Tests use fake data in temporary XDG directories, and pass no `PasteInjector`.
- **Don't change the user's shortcuts unasked.** `set-shortcut.sh meta-v` and `clipwin-setup` move Meta+V away from Klipper in the live session.
- `scripts/install.sh` is fine to run: it installs without starting the app. It does stop a running copy.

## Commands

Format after editing:

```bash
clang-format -i src/*.cpp src/*.h tests/interact.cpp
/usr/lib64/qt6/bin/qmlformat -i qml/*.qml
```

Build with tests and run them offscreen. They take about two minutes:

```bash
cmake -S . -B build -G Ninja -DCLIP_BUILD_TESTS=ON
cmake --build build
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=kde QT_QUICK_BACKEND=rhi QSG_RHI_BACKEND=opengl QT_FORCE_STDERR_LOGGING=1 build/clipwin-interact
```

Each check prints `PASS` or `FAIL`, and the run ends with a failure count. Pass a directory to save screenshots.

`./packaging/build-rpm.sh` builds the RPM from HEAD, so commit first. Output goes to `build/rpm/`.

## Layout

- `src/popupwindow`: the window, the D-Bus interface and the paste decision
- `src/clipboardmodel`: the list model, image thumbnails and the decoder allowlist
- `src/klipperstore`: reads Klipper's SQLite history read-only, with D-Bus as a fallback
- `src/pinstore`: pinned, kept and hidden entries, in `~/.local/share/clipwin`
- `src/pasteinjector`: sends keys through KWin's fake-input protocol
- `src/charactermodel`: wraps KCharSelect for the Symbols tab
- `src/colorscheme`: generates the Material scheme from the Plasma accent color
- `qml/`: the interface. `M3E/` holds the shared Material 3 Expressive components.
- `kwin/clipwin`: the KWin script that owns the shortcut and reports the active window
- `protocols/fake-input.xml`: vendored from `plasma-wayland-protocols`
- `packaging/`: the RPM spec and the per-user first-login setup

## How paste works

1. The KWin script's shortcut calls `Show` over D-Bus with the cursor position and the active window's class and id. KWin is the only component that knows these on Wayland.
2. After the shortcut has been used, the script reports every focus change through `WindowActivated`.
3. Picking an entry sets the clipboard, which has to happen while the popup still has focus, then hides the popup.
4. `tryPaste` sends the keys only once KWin reports that the original window has focus again. It waits at least 120 ms and gives up at 600 ms, leaving the entry copied and showing a notification.

## Constraints to keep

- Changing the `Show` signature or `main.js` needs the KWin script reloaded. `install.sh` unloads it first, because a loaded script keeps running its old code.
- The RPM doesn't have its own script: the spec rewrites the default shortcut in `main.js` to Meta+V with `sed`, so keep the literal `"Meta+Shift+V"` there.
- Clipboard contents come from any program. Thumbnails only go through the formats in `allowedImageFormat`, and previews must use `Text.PlainText`.
- Pin files are written only to folders others can't read, and are made private before any data goes in.
- History is read only while the popup is open. `prepareToOpen` reloads and `popupClosed` stops watching.
- A failed database read must not fall back to D-Bus straight away, because D-Bus entries have different ids and hidden entries would reappear.
- KWin looks up keysyms only in the active layout, so layouts in `NonLatinLayouts` send the physical V key instead.
- Use row-level model updates for changes the user can see, so list animations run. Use a reset only for new search results and just before opening. Performance notes are in the material-3-expressive-qt docs.
- Every animation has to honor `Motion.reduced`.

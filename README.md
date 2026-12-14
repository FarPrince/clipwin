# ClipWin

A Windows-style Win+V popup for KDE Plasma. Press the shortcut and a panel opens at the mouse with your clipboard history, emoji and every Unicode character. Pick something and it's pasted into the window you were using.

It builds on what Plasma already has: history comes from Klipper, emoji from Plasma's emoji selector, and characters from KCharSelect.

## Features

- **Clipboard:** search Klipper's history, with thumbnails for images (PNG, JPEG, GIF, BMP, WebP, HEIC, AVIF, JPEG XL, TIFF, ICO and SVG)
- **Pins:** pinned entries survive Clear all. Unpinning one that Klipper has dropped puts it back in Klipper's history.
- **Hide:** removes an entry from ClipWin only, and it stays in Klipper until Clear all
- **Emoji and Symbols:** search, categories, skin tones and Unicode blocks
- **Automatic paste:** sends Ctrl+V, or Ctrl+Shift+V in terminals, with no portal prompt or tray indicator
- **Keyboard:** type to search, arrows to move, Enter to pick, Tab to change tabs, Esc to close
- **Follows your desktop:** Material 3 Expressive design using your Plasma accent color, animation speed and scrolling settings

## Requirements

KDE Plasma 6 on Wayland. The RPM is built for Fedora 45 on x86_64.

## Install

Download the RPM from the [latest release](https://github.com/FarPrince/clipwin/releases/latest). It isn't signed, so dnf needs `--nogpgcheck`:

```bash
sudo dnf install --nogpgcheck ./clipwin-2.0.3-1.fc45.x86_64.rpm
```

Log out and back in, or set it up right away:

```bash
clipwin-setup
```

Then press **Meta+V**. The setup moves Meta+V from Klipper's popup to ClipWin, once for each user.

To give Meta+V back to Klipper, for example before uninstalling:

```bash
clipwin-set-shortcut meta-shift-v
```

## Build from source

On Fedora, install the build dependencies:

```bash
sudo dnf install cmake gcc-c++ ninja-build wayland-devel qt6-qtbase-devel qt6-qtdeclarative-devel kf6-kwidgetsaddons-devel layer-shell-qt-devel
```

Build and install to `~/.local`. This uses Meta+Shift+V, so Klipper keeps Meta+V, and it doesn't start the app:

```bash
./scripts/install.sh
```

To move this build to Meta+V:

```bash
./scripts/set-shortcut.sh meta-v
```

To build the RPM from the current commit, which also needs `rpm-build`:

```bash
./packaging/build-rpm.sh
```

## Configuration

ClipWin sends Ctrl+Shift+V to terminals. The list of window classes it treats as terminals is `terminalClasses` in `~/.config/clipwin/clipwin.conf`.

## Privacy

ClipWin only reads Klipper's history. Hiding an entry doesn't delete it from Klipper, and only Clear all does that. Pinned entries are stored unencrypted in `~/.local/share/clipwin`, in folders only your user can read.

Before pasting, ClipWin checks that focus is back on the window you came from. If it isn't, the entry stays copied and a notification tells you.

## Limitations

Automatic paste uses `org_kde_kwin_fake_input`, an internal KWin interface that could change in a future Plasma release. If it's unavailable, ClipWin copies the entry and asks you to press Ctrl+V. To check it:

```bash
clipwin --check-paste
```

## License

No license has been chosen yet.

<h1 align="center">ClipWin</h1>

<p align="center">
  <b>A Win+V style popup for KDE Plasma 6.</b><br>
  Clipboard history, emoji and every Unicode character at your mouse pointer. Pick one and it's pasted.
</p>

<p align="center">
  <img src="docs/images/clipboard.png" width="620" alt="The Clipboard tab of the ClipWin popup, showing a searchable history with pin and hide buttons">
</p>

<p align="center">
  <img src="docs/images/emoji.png" width="760" alt="The Emoji and Symbols tabs of the ClipWin popup, with emoji skin tones, a Unicode block picker and a symbol search">
</p>

It builds on what Plasma already has: history comes from Klipper, emoji from Plasma's emoji selector, and characters from KCharSelect.

## Features

- **Clipboard:** search Klipper's history, with thumbnails for images (PNG, JPEG, GIF, BMP, WebP, HEIC, AVIF, JPEG XL, TIFF, ICO and SVG).
- **Pins:** pinned entries survive Clear all. Unpinning one that Klipper has dropped puts it back in Klipper's history.
- **Hide:** removes an entry from ClipWin only. It stays in Klipper until Clear all.
- **Emoji and Symbols:** search, categories, skin tones and Unicode blocks.
- **Automatic paste:** sends Ctrl+V (Ctrl+Shift+V in terminals) with no portal prompt or tray indicator.
- **Keyboard first:** type to search, arrows to move, Enter to pick, Tab to change tabs, Esc to close.
- **Looks native:** Material 3 Expressive using your Plasma accent colour, animation speed and scrolling settings.

## Install

You need KDE Plasma 6 on Wayland. The RPM is built for Fedora 45 on x86_64.

Download the RPM from the [latest release](https://github.com/FarPrince/clipwin/releases/latest). It isn't signed, so dnf needs `--nogpgcheck`:

```bash
sudo dnf install --nogpgcheck ./clipwin-2.0.4-1.fc45.x86_64.rpm
```

Log out and back in, or set it up right away, then press **Meta+V**:

```bash
clipwin-setup
```

The setup moves Meta+V from Klipper's popup to ClipWin, once for each user. To give it back to Klipper, for example before uninstalling:

```bash
clipwin-set-shortcut meta-shift-v
```

<details>
<summary><b>Build from source</b></summary>

Install the build dependencies:

```bash
sudo dnf install cmake gcc-c++ ninja-build wayland-devel qt6-qtbase-devel qt6-qtdeclarative-devel kf6-kwidgetsaddons-devel layer-shell-qt-devel
```

Build and install to `~/.local`. This uses Meta+Shift+V so Klipper keeps Meta+V, and it doesn't start the app:

```bash
./scripts/install.sh
```

Move this build to Meta+V:

```bash
./scripts/set-shortcut.sh meta-v
```

Build the RPM from the current commit (also needs `rpm-build`):

```bash
./packaging/build-rpm.sh
```

</details>

<details>
<summary><b>Run the tests</b></summary>

They run offscreen and take about two minutes. Pass a directory as an argument to save screenshots.

```bash
cmake -S . -B build -G Ninja -DCLIP_BUILD_TESTS=ON
cmake --build build
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=kde QT_QUICK_BACKEND=rhi QSG_RHI_BACKEND=opengl QT_FORCE_STDERR_LOGGING=1 build/clipwin-interact
```

</details>

## Configuration

ClipWin sends Ctrl+Shift+V to terminals. The window classes it treats as terminals are listed as `terminalClasses` in `~/.config/clipwin/clipwin.conf`.

## Privacy

- ClipWin only reads Klipper's history. Hiding an entry doesn't delete it from Klipper. Only Clear all does.
- Pinned entries are stored unencrypted in `~/.local/share/clipwin`, in folders only your user can read.
- Before pasting, ClipWin checks that focus is back on the window you came from. If it isn't, the entry stays copied and a notification tells you.

## Limitations

Automatic paste uses `org_kde_kwin_fake_input`, an internal KWin interface that could change in a future Plasma release. If it's unavailable, ClipWin copies the entry and asks you to press Ctrl+V. To check it:

```bash
clipwin --check-paste
```

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).

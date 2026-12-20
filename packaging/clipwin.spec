# The binary links everything it builds statically and ships no separate debug data.
%global debug_package %{nil}

Name:           clipwin
Version:        2.0.4
Release:        1%{?dist}
Summary:        Windows-style clipboard, emoji and symbol popup for KDE Plasma
License:        GPL-3.0-or-later
URL:            https://github.com/FarPrince/clipwin
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  pkgconf-pkg-config
BuildRequires:  wayland-devel
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Sql)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6QuickControls2)
BuildRequires:  cmake(KF6WidgetsAddons)
BuildRequires:  cmake(LayerShellQt)

Requires:       /usr/bin/gdbus
Requires:       /usr/bin/kwriteconfig6
Requires:       kwin
Requires:       plasma-desktop
Requires:       plasma-workspace
Requires:       qt6-qtdeclarative
Recommends:     kf6-kimageformats
Recommends:     qt6-qtimageformats
Recommends:     qt6-qtsvg

%description
ClipWin opens at the mouse on Meta+V with Klipper's clipboard history, Plasma's
emoji and every Unicode character, and pastes what you pick into the window you
were using.

%prep
%autosetup

%build
%cmake -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_SHARED_LIBS=OFF
%cmake_build

%install
%cmake_install

install -d %{buildroot}%{_datadir}/kwin/scripts
cp -r kwin/clipwin %{buildroot}%{_datadir}/kwin/scripts/
sed -i 's/"Meta+Shift+V"/"Meta+V"/' %{buildroot}%{_datadir}/kwin/scripts/clipwin/contents/code/main.js
grep -q '"Meta+V"' %{buildroot}%{_datadir}/kwin/scripts/clipwin/contents/code/main.js

install -Dpm 755 scripts/set-shortcut.sh %{buildroot}%{_bindir}/clipwin-set-shortcut
install -Dpm 755 packaging/clipwin-setup %{buildroot}%{_bindir}/clipwin-setup

install -d %{buildroot}%{_sysconfdir}/xdg/autostart
install -pm 644 %{buildroot}%{_datadir}/applications/org.kde.clipwin.desktop %{buildroot}%{_sysconfdir}/xdg/autostart/
install -pm 644 packaging/org.kde.clipwin-setup.desktop %{buildroot}%{_sysconfdir}/xdg/autostart/

%files
%{_bindir}/clipwin
%{_bindir}/clipwin-set-shortcut
%{_bindir}/clipwin-setup
%{_datadir}/applications/org.kde.clipwin.desktop
%{_datadir}/dbus-1/services/org.kde.clipwin.service
%{_datadir}/kwin/scripts/clipwin/
%config(noreplace) %{_sysconfdir}/xdg/autostart/org.kde.clipwin.desktop
%config(noreplace) %{_sysconfdir}/xdg/autostart/org.kde.clipwin-setup.desktop

%changelog
* Sun Dec 20 2026 FarPrince <128195764+FarPrince@users.noreply.github.com> - 2.0.4-1
- Declare the license as GPL-3.0-or-later in the package

* Mon Dec 14 2026 FarPrince <128195764+FarPrince@users.noreply.github.com> - 2.0.3-1
- Only use Klipper history ids and file names that are plain names, so none can point outside the history folder
- Internal cleanup of duplicated code

* Sun Dec 13 2026 FarPrince <128195764+FarPrince@users.noreply.github.com> - 2.0.2-1
- Build QML as bytecode only: the binary no longer requires libQt6Qml.so.6(Qt_X.Y_PRIVATE_API), so Qt minor upgrades are no longer blocked by this package

* Tue Nov 10 2026 FarPrince <FarPrince@users.noreply.github.com> - 2.0.1-1
- Fix clipwin-setup reporting failure after it had taken Meta+V
- Fix touchpad flings stopping after one frame in the clipboard list

* Mon Nov 09 2026 FarPrince <FarPrince@users.noreply.github.com> - 2.0-1
- First packaged release, using Meta+V

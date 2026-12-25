Name:           tarsia
Version:        1.0.0
Release:        1%{?dist}
Summary:        High-Performance Linux-Native Android Gaming Environment
License:        GPL-3.0-only
URL:            https://github.com/modomedoh-a11y/Tarsia
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig
BuildRequires:  qt6-qtbase-devel
BuildRequires:  mesa-libGL-devel
BuildRequires:  wayland-devel
BuildRequires:  wayland-protocols-devel
BuildRequires:  wlroots-devel
BuildRequires:  libdrm-devel
BuildRequires:  libepoxy-devel
BuildRequires:  libxkbcommon-devel
BuildRequires:  libinput-devel
BuildRequires:  libX11-devel
BuildRequires:  libevdev-devel
BuildRequires:  pixman-devel

Requires:       qt6-qtbase
Requires:       wlroots
Requires:       lxc
Requires:       dnsmasq
Requires:       python3
Requires:       python3-requests
Requires:       python3-dbus
Requires:       python3-gobject
Requires:       gtk3
Requires:       curl
Requires:       polkit

%description
Tarsia is a high-performance, Linux-native Android emulation and containerized
gaming environment integrating an embedded wlroots Wayland compositor, zero-copy
DMA-BUF OpenGL ES rendering, and low-latency input mapping.

%prep
%autosetup -n Tarsia

%build
%cmake -S Tarsia -B build -DCMAKE_BUILD_TYPE=Release
%cmake_build

%install
%cmake_install

%post
%systemd_post tarsia-container.service
systemctl reload dbus.service polkit.service 2>/dev/null || true

%preun
%systemd_preun tarsia-container.service

%postun
%systemd_postun_with_restart tarsia-container.service

%files
%license LICENSE
%doc README.md AUTHORS.md NOTICE
%{_bindir}/Tarsia
%{_bindir}/tarsia
%{_bindir}/tarsia-compositor
%{_datadir}/tarsia/
%{_datadir}/applications/Tarsia.desktop
%{_datadir}/desktop-directories/tarsia.directory
%{_datadir}/metainfo/id.tarsia.tarsia.metainfo.xml
%{_datadir}/icons/hicolor/512x512/apps/tarsia.png
%{_datadir}/dbus-1/system.d/id.tarsia.Container.conf
%{_datadir}/dbus-1/system-services/id.tarsia.Container.service
%{_datadir}/polkit-1/actions/id.tarsia.Container.policy
/etc/polkit-1/rules.d/50-tarsia-service.rules
/etc/xdg/menus/applications-merged/tarsia.menu
/usr/lib/systemd/system/tarsia-container.service

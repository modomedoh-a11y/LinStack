#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$SCRIPT_DIR/Tarsia"
OPT_DIR="/opt/tarsia"

echo "=== Preparing Build Environment ==="
# Automatically clean stale build / CMakeCache if paths mismatch
if [ -f "$SRC_DIR/build/CMakeCache.txt" ]; then
    cached_src=$(grep "CMAKE_HOME_DIRECTORY:INTERNAL=" "$SRC_DIR/build/CMakeCache.txt" 2>/dev/null | cut -d= -f2 || true)
    if [ -n "$cached_src" ] && [ "$cached_src" != "$SRC_DIR" ]; then
        echo "Stale CMakeCache detected ($cached_src != $SRC_DIR). Cleaning build directory..."
        rm -rf "$SRC_DIR/build"
    fi
fi

echo "=== Building Tarsia ==="
cmake -S "$SRC_DIR" -B "$SRC_DIR/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$SRC_DIR/build" -j"$(nproc)"

echo "=== Installing Tarsia to $OPT_DIR (requires sudo) ==="
sudo bash -s "$OPT_DIR" "$SRC_DIR" "$SCRIPT_DIR" << 'EOF'
OPT_DIR="$1"
SRC_DIR="$2"
SCRIPT_DIR="$3"

mkdir -p "$OPT_DIR/bin" "$OPT_DIR/resources" /var/lib/tarsia/images \
    /usr/share/dbus-1/system.d /usr/share/dbus-1/system-services /usr/share/polkit-1/actions \
    /etc/polkit-1/rules.d \
    /usr/share/applications /usr/local/share/applications /usr/share/icons/hicolor/512x512/apps

# 1. Install binaries (Tarsia UI client & tarsia-compositor daemon)
install -m 755 "$SRC_DIR/build/Tarsia" "$OPT_DIR/bin/Tarsia"
install -m 755 "$SRC_DIR/build/tarsia-compositor" "$OPT_DIR/bin/tarsia-compositor"

# 2. Install Tarsia_core
rm -rf "$OPT_DIR/Tarsia_core"
cp -a "$SRC_DIR/Tarsia_core" "$OPT_DIR/Tarsia_core"
chmod +x "$OPT_DIR/Tarsia_core/tarsia.py"

# 3. Install Tarsia_Scripts (preserving existing user venv across upgrades)
if [ -d "$OPT_DIR/Tarsia_Scripts/venv" ]; then
    rm -rf /tmp/tarsia_venv_backup
    mv "$OPT_DIR/Tarsia_Scripts/venv" /tmp/tarsia_venv_backup
fi
if [ -d "$SCRIPT_DIR/Tarsia_Scripts" ]; then
    rm -rf "$OPT_DIR/Tarsia_Scripts"
    cp -a "$SCRIPT_DIR/Tarsia_Scripts" "$OPT_DIR/Tarsia_Scripts"
elif [ -d "$SCRIPT_DIR/waydroid_script" ]; then
    rm -rf "$OPT_DIR/Tarsia_Scripts"
    cp -a "$SCRIPT_DIR/waydroid_script" "$OPT_DIR/Tarsia_Scripts"
fi
if [ -d /tmp/tarsia_venv_backup ]; then
    rm -rf "$OPT_DIR/Tarsia_Scripts/venv"
    mv /tmp/tarsia_venv_backup "$OPT_DIR/Tarsia_Scripts/venv"
fi

# 4. Resolve symlinks (cp -L) when copying local system.img and vendor.img into /opt/tarsia/resources/
if [ -f "$SRC_DIR/resources/system.img" ]; then
    echo "Copying local system.img (resolving symlinks) to $OPT_DIR/resources/system.img..."
    cp -Lf "$SRC_DIR/resources/system.img" "$OPT_DIR/resources/system.img"
fi
if [ -f "$SRC_DIR/resources/vendor.img" ]; then
    echo "Copying local vendor.img (resolving symlinks) to $OPT_DIR/resources/vendor.img..."
    cp -Lf "$SRC_DIR/resources/vendor.img" "$OPT_DIR/resources/vendor.img"
fi

# Link into /var/lib/tarsia/images for container daemon
if [ -f "$OPT_DIR/resources/system.img" ]; then
    ln -sf "$OPT_DIR/resources/system.img" /var/lib/tarsia/images/system.img
fi
if [ -f "$OPT_DIR/resources/vendor.img" ]; then
    ln -sf "$OPT_DIR/resources/vendor.img" /var/lib/tarsia/images/vendor.img
fi

# 5. Create system-wide executable symlinks
ln -sf "$OPT_DIR/bin/Tarsia" /usr/local/bin/Tarsia
ln -sf "$OPT_DIR/bin/tarsia-compositor" /usr/local/bin/tarsia-compositor
ln -sf "$OPT_DIR/Tarsia_core/tarsia.py" /usr/local/bin/tarsia

# 6. Install App Icon and Desktop Launcher
ICON_SRC="$OPT_DIR/Tarsia_core/data/AppIcon.png"
if [ -f "$ICON_SRC" ]; then
    cp -f "$ICON_SRC" /usr/share/icons/hicolor/512x512/apps/tarsia.png
fi

cat > /usr/share/applications/Tarsia.desktop << 'DESKTOP_EOF'
[Desktop Entry]
Name=Tarsia
Name[ar]=ترصيع
Comment=Linux-native Android Emulator & Container
Exec=/usr/local/bin/Tarsia
Icon=tarsia
Terminal=false
Type=Application
Categories=Game;System;Emulator;Utility;Tarsia;
DESKTOP_EOF

cat > /usr/share/applications/tarsia.app.install.desktop << 'APK_DESKTOP_EOF'
[Desktop Entry]
Type=Application
Name=Install with Tarsia
Comment=Install Android Package (APK) into Tarsia
Exec=/usr/local/bin/Tarsia --install %f
Icon=tarsia
MimeType=application/vnd.android.package-archive;
NoDisplay=true
Terminal=false
APK_DESKTOP_EOF

# 7. Clean up duplicate system desktop entries & disable waydroid-container.service
systemctl disable --now waydroid-container.service 2>/dev/null || true

# Remove leftover lowercase tarsia.desktop
rm -f /usr/share/applications/tarsia.desktop /usr/local/share/applications/tarsia.desktop

# Hide duplicate Waydroid launchers and context-menu entries via /usr/local/share/applications/
for dentry in Waydroid.desktop waydroid.desktop waydroid.install.desktop waydroid.app.install.desktop waydroid.market.desktop waydroid-helper.desktop; do
    cat > "/usr/local/share/applications/$dentry" << 'OVERRIDE_EOF'
[Desktop Entry]
Type=Application
NoDisplay=true
Hidden=true
OVERRIDE_EOF
done

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database /usr/local/share/applications 2>/dev/null || true
    update-desktop-database /usr/share/applications 2>/dev/null || true
fi

# 8. Configure systemd, D-Bus & passwordless Polkit service rules
CORE_DIR="$OPT_DIR/Tarsia_core"
sed "s|/usr/bin/tarsia|$CORE_DIR/tarsia.py|g" "$CORE_DIR/systemd/tarsia-container.service" > /etc/systemd/system/tarsia-container.service
cp -f "$CORE_DIR/dbus/id.tarsia.Container.conf" /usr/share/dbus-1/system.d/
cp -f "$CORE_DIR/dbus/id.tarsia.Container.policy" /usr/share/polkit-1/actions/
cp -f "$CORE_DIR/dbus/50-tarsia-service.rules" /etc/polkit-1/rules.d/50-tarsia-service.rules
chmod 0644 /etc/polkit-1/rules.d/50-tarsia-service.rules
sed "s|/usr/bin/tarsia|$CORE_DIR/tarsia.py|g" "$CORE_DIR/dbus/id.tarsia.Container.service" > /usr/share/dbus-1/system-services/id.tarsia.Container.service

systemctl daemon-reload
systemctl reload dbus.service 2>/dev/null || true
systemctl reload polkit.service 2>/dev/null || true
rm -f /etc/udev/rules.d/99-tarsia-raw-mouse.rules
cat > /etc/udev/rules.d/99-tarsia.rules << 'UDEV_EOF'
KERNEL=="binder*", MODE="0666"
SUBSYSTEM=="binder", MODE="0666"
KERNEL=="mice", SUBSYSTEM=="input", MODE="0666"
KERNEL=="event*", SUBSYSTEM=="input", MODE="0666"
ENV{ID_INPUT_MOUSE}=="1", SUBSYSTEM=="input", MODE="0666"
KERNEL=="uinput", SUBSYSTEM=="misc", MODE="0666"
ATTRS{name}=="Tarsia Virtual Multi-Touch (tarsia)", ENV{LIBINPUT_IGNORE_DEVICE}="1"
UDEV_EOF
udevadm control --reload-rules 2>/dev/null || true
udevadm trigger 2>/dev/null || true
systemctl enable tarsia-container.service 2>/dev/null || true
if [ -f "/var/lib/tarsia/tarsia.cfg" ]; then
    if ! systemctl is-active --quiet tarsia-container.service; then
        echo "Starting tarsia-container.service..."
        systemctl start tarsia-container.service 2>/dev/null || true
    elif ! lxc-info -P /var/lib/tarsia/lxc -n tarsia -sH 2>/dev/null | grep -q "RUNNING"; then
        echo "Reloading idle tarsia-container.service with updated files..."
        systemctl restart tarsia-container.service 2>/dev/null || true
    fi
else
    echo "Notice: Container is not yet initialized (/var/lib/tarsia/tarsia.cfg not found)."
    echo "The container service will start automatically after first-time initialization via 'Tarsia' or 'sudo tarsia init'."
fi


# 10. Install SELinux Audio/Mic Policy, Polkit Helper & System-Wide WirePlumber Rule
cat > /usr/local/bin/tarsia-audio-helper << 'AUDIO_EOF'
#!/bin/bash
RT_DIR="$1"
CORE_DIR="$2"
if command -v checkmodule >/dev/null 2>&1 && command -v semodule_package >/dev/null 2>&1 && command -v semodule >/dev/null 2>&1; then
  TMP_SE=$(mktemp -d)
  cat << 'TE_EOF' > "$TMP_SE/tarsia_audio.te"
module tarsia_audio 1.0;
require {
  type spc_t;
  type container_t;
  type unconfined_t;
  type unconfined_service_t;
  type user_tmp_t;
  class unix_stream_socket { connectto read write getattr getopt setopt };
  class sock_file { read write getattr open };
  class fd use;
}
allow spc_t unconfined_t:unix_stream_socket { connectto read write getattr getopt setopt };
allow spc_t unconfined_service_t:unix_stream_socket { connectto read write getattr getopt setopt };
allow spc_t unconfined_t:fd use;
allow spc_t user_tmp_t:sock_file { read write getattr open };
allow container_t unconfined_t:unix_stream_socket { connectto read write getattr getopt setopt };
allow container_t unconfined_service_t:unix_stream_socket { connectto read write getattr getopt setopt };
allow container_t unconfined_t:fd use;
allow container_t user_tmp_t:sock_file { read write getattr open };
TE_EOF
  checkmodule -M -m -o "$TMP_SE/tarsia_audio.mod" "$TMP_SE/tarsia_audio.te" && \
  semodule_package -o "$TMP_SE/tarsia_audio.pp" -m "$TMP_SE/tarsia_audio.mod" && \
  semodule -i "$TMP_SE/tarsia_audio.pp" 2>/dev/null || true
  rm -rf "$TMP_SE"
fi
if command -v setsebool >/dev/null 2>&1; then
  setsebool -P container_use_devices 1 virt_sandbox_use_all_caps 1 2>/dev/null || true
fi
if [ -n "$RT_DIR" ] && [ -d "$RT_DIR/pulse" ]; then
  chmod 0755 "$RT_DIR/pulse" 2>/dev/null || true
  chmod 0666 "$RT_DIR/pulse/native" 2>/dev/null || true
fi
AUDIO_EOF
chmod 0755 /usr/local/bin/tarsia-audio-helper

mkdir -p /usr/share/polkit-1/actions
cat > /usr/share/polkit-1/actions/org.tarsia.audio.policy << 'AUDIO_POL_EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE policyconfig PUBLIC "-//freedesktop//DTD PolicyKit Policy Configuration 1.0//EN"
 "http://freedesktop.org">
<policyconfig>
  <action id="org.tarsia.audio.configure">
    <description>Configure Tarsia Low-Latency Audio and Microphone Access</description>
    <message>One-time authorization to configure Tarsia audio and microphone</message>
    <defaults>
      <allow_any>yes</allow_any>
      <allow_inactive>yes</allow_inactive>
      <allow_active>yes</allow_active>
    </defaults>
    <annotate key="org.freedesktop.policykit.exec.path">/usr/local/bin/tarsia-audio-helper</annotate>
  </action>
</policyconfig>
AUDIO_POL_EOF
chmod 0644 /usr/share/polkit-1/actions/org.tarsia.audio.policy

mkdir -p /etc/wireplumber/wireplumber.conf.d
cat > /etc/wireplumber/wireplumber.conf.d/51-tarsia-audio.conf << 'WP_EOF'
stream.rules = [
  {
    matches = [
      { application.name = "~Waydroid.*" }
      { node.name = "~.*waydroid.*" }
    ]
    actions = {
      update-props = {
        application.name = "Tarsia"
        application.icon-name = "tarsia"
        node.description = "Tarsia Android Audio & Mic"
      }
    }
  }
]
WP_EOF

# 9. Restore SELinux security contexts if SELinux utilities are available (Fedora/RHEL/CentOS)
if command -v restorecon >/dev/null 2>&1; then
    echo "Applying SELinux security contexts..."
    restorecon -Rv "$OPT_DIR" /var/lib/tarsia /var/lib/misc /etc/systemd/system/tarsia-container.service /usr/share/dbus-1/system* /etc/polkit-1/rules.d/50-tarsia-service.rules 2>/dev/null || true
fi
if command -v chcon >/dev/null 2>&1; then
    chcon -t bin_t "$OPT_DIR/bin/Tarsia" "$OPT_DIR/bin/tarsia-compositor" "$OPT_DIR/Tarsia_core/tarsia.py" 2>/dev/null || true
fi
EOF

# Also install launcher into current user local applications directory
mkdir -p "$HOME/.local/share/applications" "$HOME/.local/share/icons/hicolor/512x512/apps"
rm -f "$HOME/.local/share/applications/tarsia.desktop"
if [ -f "/opt/tarsia/Tarsia_core/data/AppIcon.png" ]; then
    cp -f "/opt/tarsia/Tarsia_core/data/AppIcon.png" "$HOME/.local/share/icons/hicolor/512x512/apps/tarsia.png"
fi
cat > "$HOME/.local/share/applications/Tarsia.desktop" << 'EOF'
[Desktop Entry]
Name=Tarsia
Name[ar]=ترصيع
Comment=Linux-native Android Emulator & Container
Exec=/usr/local/bin/Tarsia
Icon=tarsia
Terminal=false
Type=Application
Categories=Game;System;Emulator;Utility;Tarsia;
EOF

# Generate clean uninstaller
cat > "$SCRIPT_DIR/uninstall.sh" << 'EOF'
#!/usr/bin/env bash
echo "=== Completely Uninstalling Tarsia & Removing All Traces ==="

# 1. Stop running UI, compositor, session, LXC container, and systemd service
pkill -9 -f "tarsia-compositor" 2>/dev/null || true
pkill -9 -x "Tarsia" 2>/dev/null || true
tarsia session stop 2>/dev/null || true
sudo lxc-stop -P /var/lib/tarsia/lxc -n tarsia -k 2>/dev/null || true
sudo systemctl disable --now tarsia-container.service 2>/dev/null || true
sudo /opt/tarsia/Tarsia_core/data/scripts/tarsia-net.sh stop force 2>/dev/null || true

# 2. Safely unmount any active container filesystems & shared mounts
for mnt in $(awk '$2 ~ "^/var/lib/tarsia" || $2 ~ "tarsia/data/media" {print $2}' /proc/mounts | sort -r); do
    sudo umount -Rlf "$mnt" 2>/dev/null || true
done

# 3. Remove systemd, D-Bus, Polkit, udev, SELinux, WirePlumber, and system binaries
sudo rm -f /etc/systemd/system/tarsia-container.service /usr/lib/systemd/system/tarsia-container.service
sudo rm -rf /etc/systemd/system/tarsia-container.service.d
sudo rm -f /usr/share/dbus-1/system.d/id.tarsia.Container.conf
sudo rm -f /usr/share/dbus-1/system-services/id.tarsia.Container.service
sudo rm -f /usr/share/polkit-1/actions/id.tarsia.Container.policy
sudo rm -f /usr/share/polkit-1/actions/org.tarsia.audio.policy
sudo rm -f /usr/share/polkit-1/actions/org.tarsia.storage.policy
sudo rm -f /etc/polkit-1/rules.d/50-tarsia-service.rules
sudo rm -f /etc/udev/rules.d/99-tarsia*.rules /etc/udev/rules.d/60-tarsia-uinput.rules /etc/modules-load.d/tarsia-uinput.conf
sudo udevadm control --reload-rules 2>/dev/null || true
sudo rm -f /etc/wireplumber/wireplumber.conf.d/51-tarsia-audio.conf
sudo rm -f /usr/local/bin/tarsia-audio-helper /usr/local/bin/tarsia-storage-helper
sudo rm -f /usr/local/bin/Tarsia /usr/local/bin/tarsia-compositor /usr/local/bin/tarsia /usr/bin/tarsia
sudo rm -f /usr/local/bin/tarsia-display-bridge /usr/local/bin/tarsia_wlroots_compositor
if command -v semodule >/dev/null 2>&1; then
    sudo semodule -r tarsia_audio 2>/dev/null || true
fi
sudo rm -f /var/lib/systemd/coredump/*tarsia* /var/lib/systemd/coredump/*Tarsia*

# 4. Remove desktop entries, menus, metainfo, and icons (system & user)
sudo rm -f /usr/share/applications/Tarsia.desktop /usr/share/applications/tarsia*.desktop
sudo rm -f /usr/local/share/applications/Tarsia.desktop /usr/local/share/applications/tarsia*.desktop
sudo rm -f /usr/share/desktop-directories/tarsia.directory
sudo rm -f /usr/share/metainfo/id.tarsia.tarsia.metainfo.xml
sudo rm -f /etc/xdg/menus/applications-merged/tarsia.menu
sudo rm -f /usr/share/icons/hicolor/512x512/apps/tarsia.png
for dentry in Waydroid.desktop waydroid.desktop waydroid.install.desktop waydroid.app.install.desktop waydroid.market.desktop waydroid-helper.desktop; do
    sudo rm -f "/usr/local/share/applications/$dentry"
done
rm -f "$HOME/.local/share/applications/Tarsia.desktop" "$HOME/.local/share/applications/tarsia"*.desktop
rm -f "$HOME/.local/share/desktop-directories/tarsia.directory"
rm -f "$HOME/.local/share/icons/hicolor/512x512/apps/tarsia.png"
if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database /usr/local/share/applications 2>/dev/null || true
    sudo update-desktop-database /usr/share/applications 2>/dev/null || true
    update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
fi

# 5. Wipe /opt/tarsia, /var/lib/tarsia (container, rootfs, overlays, images), runtime & user Android data
sudo rm -rf /opt/tarsia /usr/lib/tarsia /usr/share/tarsia /var/lib/tarsia /run/tarsia-lxc
sudo rm -f /var/lib/misc/dnsmasq.tarsia0.leases
sudo rm -rf "${XDG_DATA_HOME:-$HOME/.local/share}/tarsia"
rm -rf "${XDG_DATA_HOME:-$HOME/.local/share}/Tarsia Project"
rm -rf "${XDG_DATA_HOME:-$HOME/.local/share}/test_tarsia_scripts"
rm -rf "${XDG_STATE_HOME:-$HOME/.local/state}/tarsia"
rm -rf "${XDG_STATE_HOME:-$HOME/.local/state}/Tarsia"
rm -f "${XDG_STATE_HOME:-$HOME/.local/state}/Tarsiastaterc"
rm -rf "${XDG_CONFIG_HOME:-$HOME/.config}/Tarsia"
rm -f "${XDG_RUNTIME_DIR:-/tmp}"/tarsia-compositor-* "${XDG_RUNTIME_DIR:-/tmp}"/wayland-tarsia-*

sudo systemctl daemon-reload
echo "✅ Tarsia and all Android container data have been completely removed with zero traces left."
EOF
chmod +x "$SCRIPT_DIR/uninstall.sh"
sudo cp -f "$SCRIPT_DIR/uninstall.sh" "$OPT_DIR/uninstall.sh" 2>/dev/null || true

echo "=== Tarsia installation complete! ==="
echo "Launch Tarsia from your application menu or run: Tarsia"

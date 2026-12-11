#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$SCRIPT_DIR/LinStack"
OPT_DIR="/opt/linstack"

echo "=== Preparing Build Environment ==="
# Automatically clean stale build / CMakeCache if paths mismatch
if [ -f "$SRC_DIR/build/CMakeCache.txt" ]; then
    cached_src=$(grep "CMAKE_HOME_DIRECTORY:INTERNAL=" "$SRC_DIR/build/CMakeCache.txt" 2>/dev/null | cut -d= -f2 || true)
    if [ -n "$cached_src" ] && [ "$cached_src" != "$SRC_DIR" ]; then
        echo "Stale CMakeCache detected ($cached_src != $SRC_DIR). Cleaning build directory..."
        rm -rf "$SRC_DIR/build"
    fi
fi

echo "=== Building LinStack ==="
cmake -S "$SRC_DIR" -B "$SRC_DIR/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$SRC_DIR/build" -j"$(nproc)"

echo "=== Installing LinStack to $OPT_DIR (requires sudo) ==="
sudo bash -s "$OPT_DIR" "$SRC_DIR" "$SCRIPT_DIR" << 'EOF'
OPT_DIR="$1"
SRC_DIR="$2"
SCRIPT_DIR="$3"

mkdir -p "$OPT_DIR/bin" "$OPT_DIR/resources" /var/lib/linstack/images \
    /usr/share/dbus-1/system.d /usr/share/dbus-1/system-services /usr/share/polkit-1/actions \
    /etc/polkit-1/rules.d \
    /usr/share/applications /usr/local/share/applications /usr/share/icons/hicolor/512x512/apps

# 1. Install binaries (LinStack UI client & linstack-compositor daemon)
install -m 755 "$SRC_DIR/build/LinStack" "$OPT_DIR/bin/LinStack"
install -m 755 "$SRC_DIR/build/linstack-compositor" "$OPT_DIR/bin/linstack-compositor"

# 2. Install LinStack_core
rm -rf "$OPT_DIR/LinStack_core"
cp -a "$SRC_DIR/LinStack_core" "$OPT_DIR/LinStack_core"
chmod +x "$OPT_DIR/LinStack_core/linstack.py"

# 3. Install LinStack_Scripts (preserving existing user venv across upgrades)
if [ -d "$OPT_DIR/LinStack_Scripts/venv" ]; then
    rm -rf /tmp/linstack_venv_backup
    mv "$OPT_DIR/LinStack_Scripts/venv" /tmp/linstack_venv_backup
fi
if [ -d "$SCRIPT_DIR/LinStack_Scripts" ]; then
    rm -rf "$OPT_DIR/LinStack_Scripts"
    cp -a "$SCRIPT_DIR/LinStack_Scripts" "$OPT_DIR/LinStack_Scripts"
elif [ -d "$SCRIPT_DIR/waydroid_script" ]; then
    rm -rf "$OPT_DIR/LinStack_Scripts"
    cp -a "$SCRIPT_DIR/waydroid_script" "$OPT_DIR/LinStack_Scripts"
fi
if [ -d /tmp/linstack_venv_backup ]; then
    rm -rf "$OPT_DIR/LinStack_Scripts/venv"
    mv /tmp/linstack_venv_backup "$OPT_DIR/LinStack_Scripts/venv"
fi

# 4. Resolve symlinks (cp -L) when copying local system.img and vendor.img into /opt/linstack/resources/
if [ -f "$SRC_DIR/resources/system.img" ] && [ ! -f "$OPT_DIR/resources/system.img" ]; then
    echo "Copying local system.img (resolving symlinks) to $OPT_DIR/resources/system.img..."
    cp -L "$SRC_DIR/resources/system.img" "$OPT_DIR/resources/system.img"
fi
if [ -f "$SRC_DIR/resources/vendor.img" ] && [ ! -f "$OPT_DIR/resources/vendor.img" ]; then
    echo "Copying local vendor.img (resolving symlinks) to $OPT_DIR/resources/vendor.img..."
    cp -L "$SRC_DIR/resources/vendor.img" "$OPT_DIR/resources/vendor.img"
fi

# Link into /var/lib/linstack/images for container daemon
if [ -f "$OPT_DIR/resources/system.img" ]; then
    ln -sf "$OPT_DIR/resources/system.img" /var/lib/linstack/images/system.img
fi
if [ -f "$OPT_DIR/resources/vendor.img" ]; then
    ln -sf "$OPT_DIR/resources/vendor.img" /var/lib/linstack/images/vendor.img
fi

# 5. Create system-wide executable symlinks
ln -sf "$OPT_DIR/bin/LinStack" /usr/local/bin/LinStack
ln -sf "$OPT_DIR/bin/linstack-compositor" /usr/local/bin/linstack-compositor
ln -sf "$OPT_DIR/LinStack_core/linstack.py" /usr/local/bin/linstack

# 6. Install App Icon and Desktop Launcher
ICON_SRC="$OPT_DIR/LinStack_core/data/AppIcon.png"
if [ -f "$ICON_SRC" ]; then
    cp -f "$ICON_SRC" /usr/share/icons/hicolor/512x512/apps/linstack.png
fi

cat > /usr/share/applications/LinStack.desktop << 'DESKTOP_EOF'
[Desktop Entry]
Name=LinStack
Comment=Linux-native Android Emulator & Container
Exec=/usr/local/bin/LinStack
Icon=linstack
Terminal=false
Type=Application
Categories=Game;System;Emulator;Utility;LinStack;
DESKTOP_EOF

cat > /usr/share/applications/linstack.app.install.desktop << 'APK_DESKTOP_EOF'
[Desktop Entry]
Type=Application
Name=Install with LinStack
Comment=Install Android Package (APK) into LinStack
Exec=/usr/local/bin/LinStack --install %f
Icon=linstack
MimeType=application/vnd.android.package-archive;
NoDisplay=true
Terminal=false
APK_DESKTOP_EOF

# 7. Clean up duplicate system desktop entries & disable waydroid-container.service
systemctl disable --now waydroid-container.service 2>/dev/null || true

# Remove leftover lowercase Linstack.desktop
rm -f /usr/share/applications/Linstack.desktop /usr/local/share/applications/Linstack.desktop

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
CORE_DIR="$OPT_DIR/LinStack_core"
sed "s|/usr/bin/linstack|$CORE_DIR/linstack.py|g" "$CORE_DIR/systemd/linstack-container.service" > /etc/systemd/system/linstack-container.service
cp -f "$CORE_DIR/dbus/id.linstack.Container.conf" /usr/share/dbus-1/system.d/
cp -f "$CORE_DIR/dbus/id.linstack.Container.policy" /usr/share/polkit-1/actions/
cp -f "$CORE_DIR/dbus/50-linstack-service.rules" /etc/polkit-1/rules.d/50-linstack-service.rules
chmod 0644 /etc/polkit-1/rules.d/50-linstack-service.rules
sed "s|/usr/bin/linstack|$CORE_DIR/linstack.py|g" "$CORE_DIR/dbus/id.linstack.Container.service" > /usr/share/dbus-1/system-services/id.linstack.Container.service

systemctl daemon-reload
systemctl reload dbus.service 2>/dev/null || true
systemctl reload polkit.service 2>/dev/null || true
rm -f /etc/udev/rules.d/99-linstack-raw-mouse.rules
cat > /etc/udev/rules.d/99-linstack.rules << 'UDEV_EOF'
KERNEL=="binder*", MODE="0666"
SUBSYSTEM=="binder", MODE="0666"
KERNEL=="mice", SUBSYSTEM=="input", MODE="0666"
KERNEL=="event*", SUBSYSTEM=="input", MODE="0666"
ENV{ID_INPUT_MOUSE}=="1", SUBSYSTEM=="input", MODE="0666"
KERNEL=="uinput", SUBSYSTEM=="misc", MODE="0666"
ATTRS{name}=="LinStack Virtual Multi-Touch (Linstack)", ENV{LIBINPUT_IGNORE_DEVICE}="1"
UDEV_EOF
udevadm control --reload-rules 2>/dev/null || true
udevadm trigger 2>/dev/null || true
systemctl enable linstack-container.service 2>/dev/null || true
if [ -f "/var/lib/linstack/linstack.cfg" ]; then
    if ! systemctl is-active --quiet linstack-container.service; then
        echo "Starting linstack-container.service..."
        systemctl start linstack-container.service 2>/dev/null || true
    elif ! lxc-info -P /var/lib/linstack/lxc -n linstack -sH 2>/dev/null | grep -q "RUNNING"; then
        echo "Reloading idle linstack-container.service with updated files..."
        systemctl restart linstack-container.service 2>/dev/null || true
    fi
else
    echo "Notice: Container is not yet initialized (/var/lib/linstack/linstack.cfg not found)."
    echo "The container service will start automatically after first-time initialization via 'LinStack' or 'sudo linstack init'."
fi


# 10. Install SELinux Audio/Mic Policy, Polkit Helper & System-Wide WirePlumber Rule
cat > /usr/local/bin/linstack-audio-helper << 'AUDIO_EOF'
#!/bin/bash
RT_DIR="$1"
CORE_DIR="$2"
if command -v checkmodule >/dev/null 2>&1 && command -v semodule_package >/dev/null 2>&1 && command -v semodule >/dev/null 2>&1; then
  TMP_SE=$(mktemp -d)
  cat << 'TE_EOF' > "$TMP_SE/linstack_audio.te"
module linstack_audio 1.0;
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
  checkmodule -M -m -o "$TMP_SE/linstack_audio.mod" "$TMP_SE/linstack_audio.te" && \
  semodule_package -o "$TMP_SE/linstack_audio.pp" -m "$TMP_SE/linstack_audio.mod" && \
  semodule -i "$TMP_SE/linstack_audio.pp" 2>/dev/null || true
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
chmod 0755 /usr/local/bin/linstack-audio-helper

mkdir -p /usr/share/polkit-1/actions
cat > /usr/share/polkit-1/actions/org.linstack.audio.policy << 'AUDIO_POL_EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE policyconfig PUBLIC "-//freedesktop//DTD PolicyKit Policy Configuration 1.0//EN"
 "http://freedesktop.org">
<policyconfig>
  <action id="org.linstack.audio.configure">
    <description>Configure LinStack Low-Latency Audio and Microphone Access</description>
    <message>One-time authorization to configure LinStack audio and microphone</message>
    <defaults>
      <allow_any>yes</allow_any>
      <allow_inactive>yes</allow_inactive>
      <allow_active>yes</allow_active>
    </defaults>
    <annotate key="org.freedesktop.policykit.exec.path">/usr/local/bin/linstack-audio-helper</annotate>
  </action>
</policyconfig>
AUDIO_POL_EOF
chmod 0644 /usr/share/polkit-1/actions/org.linstack.audio.policy

mkdir -p /etc/wireplumber/wireplumber.conf.d
cat > /etc/wireplumber/wireplumber.conf.d/51-linstack-audio.conf << 'WP_EOF'
stream.rules = [
  {
    matches = [
      { application.name = "~Waydroid.*" }
      { node.name = "~.*waydroid.*" }
    ]
    actions = {
      update-props = {
        application.name = "LinStack"
        application.icon-name = "linstack"
        node.description = "LinStack Android Audio & Mic"
      }
    }
  }
]
WP_EOF

# 9. Restore SELinux security contexts if SELinux utilities are available (Fedora/RHEL/CentOS)
if command -v restorecon >/dev/null 2>&1; then
    echo "Applying SELinux security contexts..."
    restorecon -Rv "$OPT_DIR" /var/lib/linstack /var/lib/misc /etc/systemd/system/linstack-container.service /usr/share/dbus-1/system* /etc/polkit-1/rules.d/50-linstack-service.rules 2>/dev/null || true
fi
if command -v chcon >/dev/null 2>&1; then
    chcon -t bin_t "$OPT_DIR/bin/LinStack" "$OPT_DIR/bin/linstack-compositor" "$OPT_DIR/LinStack_core/linstack.py" 2>/dev/null || true
fi
EOF

# Also install launcher into current user local applications directory
mkdir -p "$HOME/.local/share/applications" "$HOME/.local/share/icons/hicolor/512x512/apps"
rm -f "$HOME/.local/share/applications/Linstack.desktop"
if [ -f "/opt/linstack/LinStack_core/data/AppIcon.png" ]; then
    cp -f "/opt/linstack/LinStack_core/data/AppIcon.png" "$HOME/.local/share/icons/hicolor/512x512/apps/linstack.png"
fi
cat > "$HOME/.local/share/applications/LinStack.desktop" << 'EOF'
[Desktop Entry]
Name=LinStack
Comment=Linux-native Android Emulator & Container
Exec=/usr/local/bin/LinStack
Icon=linstack
Terminal=false
Type=Application
Categories=Game;System;Emulator;Utility;LinStack;
EOF

# Generate clean uninstaller
cat > "$SCRIPT_DIR/uninstall.sh" << 'EOF'
#!/usr/bin/env bash
echo "Uninstalling LinStack from /opt/linstack..."
sudo systemctl disable --now linstack-container.service 2>/dev/null || true
sudo rm -f /etc/systemd/system/linstack-container.service
sudo rm -f /usr/share/dbus-1/system.d/id.linstack.Container.conf
sudo rm -f /usr/share/dbus-1/system-services/id.linstack.Container.service
sudo rm -f /usr/share/polkit-1/actions/id.linstack.Container.policy
sudo rm -f /etc/polkit-1/rules.d/50-linstack-service.rules
sudo rm -f /usr/local/bin/LinStack /usr/local/bin/linstack-compositor /usr/local/bin/linstack
sudo rm -f /usr/share/applications/LinStack.desktop /usr/share/applications/linstack.app.install.desktop /usr/share/icons/hicolor/512x512/apps/linstack.png
sudo rm -f /usr/share/applications/Linstack.desktop /usr/local/share/applications/Linstack.desktop
for dentry in Waydroid.desktop waydroid.desktop waydroid.install.desktop waydroid.app.install.desktop waydroid.market.desktop waydroid-helper.desktop; do
    sudo rm -f "/usr/local/share/applications/$dentry"
done
rm -f "$HOME/.local/share/applications/LinStack.desktop" "$HOME/.local/share/applications/Linstack.desktop" "$HOME/.local/share/icons/hicolor/512x512/apps/linstack.png"
if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database /usr/local/share/applications 2>/dev/null || true
    sudo update-desktop-database /usr/share/applications 2>/dev/null || true
fi
sudo systemctl daemon-reload
sudo rm -f /etc/wireplumber/wireplumber.conf.d/51-linstack-audio.conf /usr/local/bin/linstack-audio-helper /usr/share/polkit-1/actions/org.linstack.audio.policy
sudo rm -rf /opt/linstack
echo "LinStack has been completely removed."
EOF
chmod +x "$SCRIPT_DIR/uninstall.sh"
sudo cp -f "$SCRIPT_DIR/uninstall.sh" "$OPT_DIR/uninstall.sh" 2>/dev/null || true

echo "=== LinStack installation complete! ==="
echo "Launch LinStack from your application menu or run: LinStack"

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

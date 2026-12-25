#!/usr/bin/env bash
echo "Uninstalling Tarsia from /opt/tarsia..."
sudo systemctl disable --now tarsia-container.service 2>/dev/null || true
sudo rm -f /etc/systemd/system/tarsia-container.service
sudo rm -f /usr/share/dbus-1/system.d/id.tarsia.Container.conf
sudo rm -f /usr/share/dbus-1/system-services/id.tarsia.Container.service
sudo rm -f /usr/share/polkit-1/actions/id.tarsia.Container.policy
sudo rm -f /etc/polkit-1/rules.d/50-tarsia-service.rules
sudo rm -f /usr/local/bin/Tarsia /usr/local/bin/tarsia-compositor /usr/local/bin/tarsia
sudo rm -f /usr/share/applications/Tarsia.desktop /usr/share/applications/tarsia.app.install.desktop /usr/share/icons/hicolor/512x512/apps/tarsia.png
sudo rm -f /usr/share/applications/tarsia.desktop /usr/local/share/applications/tarsia.desktop
for dentry in Waydroid.desktop waydroid.desktop waydroid.install.desktop waydroid.app.install.desktop waydroid.market.desktop waydroid-helper.desktop; do
    sudo rm -f "/usr/local/share/applications/$dentry"
done
rm -f "$HOME/.local/share/applications/Tarsia.desktop" "$HOME/.local/share/applications/tarsia.desktop" "$HOME/.local/share/icons/hicolor/512x512/apps/tarsia.png"
if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database /usr/local/share/applications 2>/dev/null || true
    sudo update-desktop-database /usr/share/applications 2>/dev/null || true
fi
sudo systemctl daemon-reload
sudo rm -f /etc/wireplumber/wireplumber.conf.d/51-tarsia-audio.conf /usr/local/bin/tarsia-audio-helper /usr/share/polkit-1/actions/org.tarsia.audio.policy
sudo rm -rf /opt/tarsia
echo "Tarsia has been completely removed."

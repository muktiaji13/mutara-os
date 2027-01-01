#!/usr/bin/env bash
# Task 6: Chroot GNOME/Snapd Debloat, Kali-Pro XFCE Desktop, Zsh & Jammy Dev Base.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"
source "${SCRIPT_DIR}/lib/chroot-guard.sh"

if [[ "${EUID}" -ne 0 ]]; then
  log_err "Please run $0 with sudo."
  exit 1
fi

SQUASHFS_ROOT="${MUTARA_BUILD_ROOT}/squashfs-root"
OVERLAY_SRC="${MUTARA_REPO_ROOT}/rootfs-overlay"
assert_on_hdd "${SQUASHFS_ROOT}"

trap 'cleanup_chroot_mounts "${SQUASHFS_ROOT}"' EXIT INT TERM
enter_chroot_mounts "${SQUASHFS_ROOT}"

log_info "1/5 Staging IPv4 APT config and full Ubuntu 22.04 Jammy APT sources..."
cp -a "${OVERLAY_SRC}/etc/apt/apt.conf.d/99force-ipv4" "${SQUASHFS_ROOT}/etc/apt/apt.conf.d/99force-ipv4"
mkdir -p "${SQUASHFS_ROOT}/etc/apt/preferences.d"
cp -a "${OVERLAY_SRC}/etc/apt/preferences.d/nosnap.pref" "${SQUASHFS_ROOT}/etc/apt/preferences.d/nosnap.pref"
cp -a "${OVERLAY_SRC}/etc/apt/preferences.d/mozilla-firefox.pref" "${SQUASHFS_ROOT}/etc/apt/preferences.d/mozilla-firefox.pref"

cat > "${SQUASHFS_ROOT}/etc/apt/sources.list" <<'EOF'
deb http://archive.ubuntu.com/ubuntu jammy main restricted universe multiverse
deb http://archive.ubuntu.com/ubuntu jammy-updates main restricted universe multiverse
deb http://archive.ubuntu.com/ubuntu jammy-backports main restricted universe multiverse
deb http://security.ubuntu.com/ubuntu jammy-security main restricted universe multiverse
EOF

log_info "2/5 Running GNOME/Snapd/Office debloat and installing XFCE + Jammy developer base..."
chroot "${SQUASHFS_ROOT}" /bin/bash -euxo pipefail <<'CHROOT_EOF'
export DEBIAN_FRONTEND=noninteractive
export HOME=/root
export TMPDIR=/tmp
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export LC_ALL=C.UTF-8
dpkg --configure -a || true
APT_OPTS=(-y -o Dpkg::Options::="--force-confdef" -o Dpkg::Options::="--force-confold")

# Protect kernel, firmware, live-boot Casper, NetworkManager, audio, Xorg, Plymouth, and GRUB shims
PROTECT_PKGS=()
for p in \
  casper lupin-casper user-setup os-prober \
  initramfs-tools plymouth plymouth-label \
  network-manager wpasupplicant wireless-tools \
  xserver-xorg xserver-xorg-core xinit x11-xserver-utils dbus-x11 \
  pipewire pulseaudio alsa-utils \
  sudo systemd systemd-sysv udev \
  grub-common grub-pc-bin grub-efi-amd64-bin grub-efi-amd64-signed shim-signed \
  linux-firmware; do
  if dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "install ok installed"; then
    PROTECT_PKGS+=("$p")
  fi
done
while IFS= read -r kp; do
  [[ -n "$kp" ]] && PROTECT_PKGS+=("$kp")
done < <(dpkg-query -W -f='${Package}\n' 'linux-image-*' 'linux-modules-*' 'linux-headers-*' 'linux-generic*' 2>/dev/null || true)

if (( ${#PROTECT_PKGS[@]} > 0 )); then
  apt-mark manual "${PROTECT_PKGS[@]}" >/dev/null
fi

# Purge Snapd, GNOME Shell, GDM3, Ubiquity GNOME frontend, LibreOffice, Thunderbird, Games, Tracker, Telemetry
PURGE_PATTERNS=(
  snapd
  ubuntu-desktop ubuntu-desktop-minimal ubuntu-session
  gnome-shell 'gnome-shell-*' gdm3
  nautilus 'nautilus-*'
  gnome-software 'gnome-software-*'
  gnome-control-center 'gnome-control-center-*'
  gnome-terminal 'gnome-initial-setup*'
  'libreoffice-*' 'thunderbird*'
  'totem*' 'rhythmbox*' 'shotwell*' 'cheese*' 'remmina*' 'transmission-*'
  'aisleriot*' 'gnome-mahjongg*' 'gnome-mines*' 'gnome-sudoku*'
  'tracker*' 'packagekit*'
  'ubiquity*'
  apport 'apport-*' whoopsie kerneloops
  update-notifier 'update-manager*'
  zsys 'system-config-printer*'
  xfce4-terminal plank bamfdaemon 'libplank*'
  'xdg-desktop-portal-gnome*' 'thunar*'
  'libwebkit2gtk-*' 'libjavascriptcoregtk-*'
  yelp libyelp0 gnome-user-docs ubuntu-docs zenity zenity-common
  libllvm13
  ibus ibus-data 'ibus-*' libpinyin13 libpinyin-data mozc-server
  'mythes-*' 'hyphen-*' 'language-pack-gnome-*'
  'ubuntu-wallpapers*' fonts-arphic-uming fonts-arphic-ukai
  libicu-dev
)
TO_PURGE=()
for pat in "${PURGE_PATTERNS[@]}"; do
  while IFS= read -r found; do
    [[ -n "$found" ]] && TO_PURGE+=("$found")
  done < <(dpkg-query -W -f='${Package}\t${Status}\n' "$pat" 2>/dev/null | awk -F'\t' '$2 == "install ok installed" {print $1}' || true)
done

if (( ${#TO_PURGE[@]} > 0 )); then
  apt-get purge "${APT_OPTS[@]}" "${TO_PURGE[@]}"
fi
apt-get autoremove --purge "${APT_OPTS[@]}"
rm -rf /snap /var/snap /var/lib/snapd /var/cache/snapd

apt-get update

# Configure Mozilla Official APT Repository for native non-Snap Firefox
install -d -m 0755 /etc/apt/keyrings
apt-get install "${APT_OPTS[@]}" --no-install-recommends curl wget ca-certificates gnupg
curl -4fsSL https://packages.mozilla.org/apt/repo-signing-key.gpg -o /etc/apt/keyrings/packages.mozilla.org.asc
chmod 0644 /etc/apt/keyrings/packages.mozilla.org.asc
cat > /etc/apt/sources.list.d/mozilla.list <<'MOZ_EOF'
deb [signed-by=/etc/apt/keyrings/packages.mozilla.org.asc] https://packages.mozilla.org/apt mozilla main
MOZ_EOF

apt-get update

# Set LightDM as default display manager preseed
echo "lightdm shared/default-x-display-manager select lightdm" | debconf-set-selections

# Install Kali-Pro XFCE 4 desktop, LightDM, GTK4, Kitty, Picom, Zsh, zram, SSH, Firefox .deb, Calamares & dev tools
apt-get install "${APT_OPTS[@]}" --no-install-recommends \
  xfce4-session xfwm4 xfce4-panel xfce4-settings xfdesktop4 xfconf \
  xfce4-whiskermenu-plugin kitty picom x11-utils mesa-utils xfce4-notifyd \
  xfce4-pulseaudio-plugin xfce4-power-manager xfce4-power-manager-plugins \
  xfce4-screenshooter mousepad ristretto \
  dolphin kio-extras file-roller qt5ct libqt5svg5 kde-style-breeze konsole-kpart ffmpegthumbs \
  gvfs gvfs-backends gvfs-fuse udisks2 policykit-1-gnome \
  network-manager-gnome iwd iw pavucontrol pulseaudio-utils brightnessctl libnotify-bin \
  bluez blueman rfkill \
  lightdm liblightdm-gobject-1-0 \
  libgtk-3-0 libgtk-4-1 librsvg2-common \
  dconf-cli dconf-gsettings-backend gsettings-desktop-schemas xdg-desktop-portal xdg-desktop-portal-gtk \
  papirus-icon-theme adwaita-icon-theme-full fonts-inter fonts-jetbrains-mono fonts-dejavu-core \
  zsh zsh-autosuggestions zsh-syntax-highlighting \
  zram-tools openssh-server openssh-client \
  git build-essential pkg-config python3 python3-pip python3-venv \
  ripgrep fd-find jq unzip p7zip-full zstd htop wmctrl xdotool \
  casper user-setup firefox calamares squashfs-tools linux-generic-hwe-22.04

# Install fastfetch native amd64 .deb (with lightweight fallback if GitHub unreachable)
if curl -4fsSL -o /tmp/fastfetch.deb https://github.com/fastfetch-cli/fastfetch/releases/latest/download/fastfetch-linux-amd64.deb; then
  dpkg -i /tmp/fastfetch.deb || apt-get install -f "${APT_OPTS[@]}"
  rm -f /tmp/fastfetch.deb
else
  apt-get install "${APT_OPTS[@]}" --no-install-recommends neofetch
  ln -sf /usr/bin/neofetch /usr/local/bin/fastfetch
fi

# Default shell -> Zsh
sed -i 's|^#\?SHELL=.*|SHELL=/usr/bin/zsh|' /etc/default/useradd || true
sed -i 's|^#\?DSHELL=.*|DSHELL=/usr/bin/zsh|' /etc/adduser.conf || true
chsh -s /usr/bin/zsh root || usermod -s /usr/bin/zsh root

# Disable background auto-upgrade, KDE Baloo file indexer CPU spikes, nm-applet (replaced by mutara-osd Wi-Fi flyout), picom/plank autostart (governed by mutara-profile sync-ui), and geoclue demo autostart
for auto_mask in /etc/xdg/autostart/baloo_file.desktop /etc/xdg/autostart/nm-applet.desktop /etc/xdg/autostart/geoclue-demo-agent.desktop /etc/xdg/autostart/picom.desktop /etc/xdg/autostart/plank.desktop; do
  if [[ -f "${auto_mask}" ]] && ! grep -q '^Hidden=true' "${auto_mask}"; then
    printf '\nHidden=true\n' >> "${auto_mask}"
  fi
done
if [[ -f /usr/share/applications/qt5ct.desktop ]] && ! grep -q '^NoDisplay=true' /usr/share/applications/qt5ct.desktop; then
  printf '\nNoDisplay=true\n' >> /usr/share/applications/qt5ct.desktop
fi
systemctl disable apt-daily.timer apt-daily-upgrade.timer unattended-upgrades.service 2>/dev/null || true

# Trim Ubuntu Live's 65 pre-seeded supported.d locales down to en_US.UTF-8 + id_ID.UTF-8 so Calamares locale-gen finishes in ~3s on Celeron N4020
rm -f /var/lib/locales/supported.d/*
printf 'en_US.UTF-8 UTF-8\nid_ID.UTF-8 UTF-8\n' > /var/lib/locales/supported.d/local
/usr/sbin/locale-gen en_US.UTF-8 id_ID.UTF-8

# Enforce strict zero-autostart Bluetooth policy (never on at boot; stopped on RAM Saver)
systemctl disable bluetooth.service 2>/dev/null || true
if [[ -f /usr/share/applications/blueman-manager.desktop ]]; then
  sed -i 's|^Exec=.*|Exec=/usr/local/bin/mutara-bluetooth manager|' /usr/share/applications/blueman-manager.desktop || true
fi
if [[ -f /usr/share/applications/blueman-adapters.desktop ]]; then
  sed -i 's|^Exec=.*|Exec=/usr/local/bin/mutara-bluetooth adapters|' /usr/share/applications/blueman-adapters.desktop || true
fi
echo "/usr/sbin/lightdm" > /etc/X11/default-display-manager
CHROOT_EOF

log_info "3/5 Applying MutaraOS declarative rootfs-overlay..."
cp -a "${OVERLAY_SRC}/." "${SQUASHFS_ROOT}/"
ln -sf ../usr/lib/os-release "${SQUASHFS_ROOT}/etc/os-release"
cp -a "${OVERLAY_SRC}/etc/skel/.zshrc" "${SQUASHFS_ROOT}/root/.zshrc"
chmod 0755 \
  "${SQUASHFS_ROOT}/usr/local/bin/dolphin" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-profile" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-bluetooth" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-android" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-tinydroid" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-efi-postinstall"
chmod 0644 "${SQUASHFS_ROOT}/etc/profile.d/mutara-perf.sh" \
  "${SQUASHFS_ROOT}/etc/X11/Xsession.d/90mutara-qt" \
  "${SQUASHFS_ROOT}/usr/share/keyrings/mutara-archive-keyring.gpg" \
  "${SQUASHFS_ROOT}/etc/apt/sources.list.d/mutara.list"
if [[ -f "${SQUASHFS_ROOT}/usr/lib/x86_64-linux-gnu/qt5/plugins/styles/breeze.so" ]] && [[ -f "${SQUASHFS_ROOT}/etc/skel/.config/qt5ct/qt5ct.conf" ]]; then
  sed -i 's|^style=.*|style=Breeze|' "${SQUASHFS_ROOT}/etc/skel/.config/qt5ct/qt5ct.conf"
fi

if [[ -f "${SQUASHFS_ROOT}/usr/share/xdg-desktop-portal/portals/gtk.portal" ]]; then
  sed -i 's|^UseIn=.*|UseIn=gnome;xfce;|' "${SQUASHFS_ROOT}/usr/share/xdg-desktop-portal/portals/gtk.portal"
fi

# Ensure XFCE system-wide fallback panel matches skel
if [[ -d "${SQUASHFS_ROOT}/etc/xdg/xfce4/panel" ]]; then
  cp -a "${OVERLAY_SRC}/etc/skel/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml" \
    "${SQUASHFS_ROOT}/etc/xdg/xfce4/panel/default.xml"
fi

log_info "4/5 Hardening SSH host key generation for first boot & enabling services..."
rm -f "${SQUASHFS_ROOT}"/etc/ssh/ssh_host_*
chroot "${SQUASHFS_ROOT}" /bin/bash -euxo pipefail <<'SVC_EOF'
export TMPDIR=/tmp
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
systemctl enable mutara-ssh-keygen.service
systemctl enable ssh.service || systemctl enable sshd.service || true
systemctl enable zramswap.service || true
systemctl enable iwd.service || true
systemctl disable wpa_supplicant.service 2>/dev/null || true
ln -sf /dev/null /etc/systemd/system/wpa_supplicant.service
ln -sf /dev/null /etc/systemd/system/dbus-fi.w1.wpa_supplicant1.service
systemctl enable NetworkManager.service || true
systemctl set-default graphical.target
SVC_EOF

log_info "5/5 Unmounting chroot bind mounts..."
cleanup_chroot_mounts "${SQUASHFS_ROOT}"
trap - EXIT INT TERM
assert_no_active_mounts "${SQUASHFS_ROOT}"
log_info "Task 6 base provisioning complete."

#!/usr/bin/env bash
# Task 8a: Compiles and installs Mutara Design System across rootfs + ISO boot tree, configures Casper/LightDM/Plymouth/Calamares, rebuilds initramfs, and runs pre-pack cleanliness gate.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/lib/common.sh"
source "${SCRIPT_DIR}/lib/chroot-guard.sh"

if [[ "${EUID}" -ne 0 ]]; then
  log_err "Please run $0 with sudo."
  exit 1
fi

SQUASHFS_ROOT="${MUTARA_BUILD_ROOT}/squashfs-root"
ISO_EXTRACT="${MUTARA_BUILD_ROOT}/iso-extract"
DESIGN_OUT="${MUTARA_BUILD_ROOT}/design-out"
OVERLAY_SRC="${MUTARA_REPO_ROOT}/rootfs-overlay"

assert_on_hdd "${SQUASHFS_ROOT}"
assert_on_hdd "${ISO_EXTRACT}"

log_info "1/6 Compiling centralized Mutara Design System outputs from tokens.json..."
rm -rf "${DESIGN_OUT}"
python3 "${MUTARA_REPO_ROOT}/design-system/build-tokens.py" --out-dir "${DESIGN_OUT}"

log_info "2/6 Installing compiled Design System, themes, icons, wallpapers, Plymouth, GRUB & Calamares..."
cp -a "${OVERLAY_SRC}/." "${SQUASHFS_ROOT}/"
ln -sf ../usr/lib/os-release "${SQUASHFS_ROOT}/etc/os-release"
cp -f "${OVERLAY_SRC}/etc/skel/.zshrc" "${SQUASHFS_ROOT}/root/.zshrc"
chmod 0755 \
  "${SQUASHFS_ROOT}/usr/local/bin/dolphin" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-profile" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-bluetooth" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-android" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-tinydroid" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-efi-postinstall" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-installer" \
  "${SQUASHFS_ROOT}/usr/local/bin/mutara-calamares-cleanup" \
  "${SQUASHFS_ROOT}/etc/NetworkManager/dispatcher.d/70-mutara-wifi-powersave-off"
chmod 0755 "${SQUASHFS_ROOT}/etc/skel/Desktop/install-mutara-os.desktop"
if [[ -f "${SQUASHFS_ROOT}/usr/share/applications/rustgravity.desktop" ]]; then
  sed -i 's|^Exec=.*|Exec=env WEBKIT_DISABLE_COMPOSITING_MODE=1 WEBKIT_DISABLE_DMABUF_RENDERER=1 /usr/bin/rustgravity|' \
    "${SQUASHFS_ROOT}/usr/share/applications/rustgravity.desktop"
fi

# Copy compiled usr/ and etc/ assets into squashfs-root
cp -a "${DESIGN_OUT}/usr/." "${SQUASHFS_ROOT}/usr/"
cp -a "${DESIGN_OUT}/etc/." "${SQUASHFS_ROOT}/etc/"
if [[ -f "${SQUASHFS_ROOT}/usr/lib/x86_64-linux-gnu/qt5/plugins/styles/breeze.so" ]] && [[ -f "${SQUASHFS_ROOT}/etc/skel/.config/qt5ct/qt5ct.conf" ]]; then
  sed -i 's|^style=.*|style=Breeze|' "${SQUASHFS_ROOT}/etc/skel/.config/qt5ct/qt5ct.conf"
fi
for auto_mask in \
  "${SQUASHFS_ROOT}/etc/xdg/autostart/baloo_file.desktop" \
  "${SQUASHFS_ROOT}/etc/xdg/autostart/nm-applet.desktop" \
  "${SQUASHFS_ROOT}/etc/xdg/autostart/geoclue-demo-agent.desktop" \
  "${SQUASHFS_ROOT}/etc/xdg/autostart/picom.desktop" \
  "${SQUASHFS_ROOT}/etc/xdg/autostart/plank.desktop"; do
  if [[ -f "${auto_mask}" ]] && ! grep -q '^Hidden=true' "${auto_mask}"; then
    printf '\nHidden=true\n' >> "${auto_mask}"
  fi
done
rm -rf "${SQUASHFS_ROOT}/etc/skel/.config/xfce4/terminal"

# Mirror Calamares branding into /usr/share/calamares/branding/mutara as well
mkdir -p "${SQUASHFS_ROOT}/usr/share/calamares/branding/mutara"
cp -a "${DESIGN_OUT}/etc/calamares/branding/mutara/." "${SQUASHFS_ROOT}/usr/share/calamares/branding/mutara/"

# Install GRUB theme into BOTH installed rootfs AND outer Live ISO boot/grub
mkdir -p "${SQUASHFS_ROOT}/boot/grub/themes/mutara" "${ISO_EXTRACT}/boot/grub/themes/mutara"
cp -a "${DESIGN_OUT}/boot/grub/themes/mutara/." "${SQUASHFS_ROOT}/boot/grub/themes/mutara/"
cp -a "${DESIGN_OUT}/boot/grub/themes/mutara/." "${ISO_EXTRACT}/boot/grub/themes/mutara/"
cp -f "${DESIGN_OUT}/boot/grub/grub.cfg" "${ISO_EXTRACT}/boot/grub/grub.cfg"
cp -f "${DESIGN_OUT}/boot/grub/loopback.cfg" "${ISO_EXTRACT}/boot/grub/loopback.cfg"

if [[ -d "${ISO_EXTRACT}/.disk" ]]; then
  printf 'MutaraOS 0.5.0 LTS "Slate" - Release amd64 (%s)\n' "$(date -u +%Y%m%d)" > "${ISO_EXTRACT}/.disk/info"
fi

cat > "${SQUASHFS_ROOT}/etc/default/grub" <<'EOF'
GRUB_DEFAULT=0
GRUB_TIMEOUT_STYLE=menu
GRUB_TIMEOUT=5
GRUB_DISTRIBUTOR="MutaraOS"
GRUB_CMDLINE_LINUX_DEFAULT="quiet splash loglevel=0 systemd.show_status=false vt.global_cursor_default=0 intel_idle.max_cstate=1 i915.enable_psr=0 i915.enable_fbc=0 nvme_core.default_ps_max_latency_us=0 pcie_aspm.policy=performance"
GRUB_CMDLINE_LINUX=""
GRUB_THEME="/boot/grub/themes/mutara/theme.txt"
EOF

log_info "3/6 Writing Casper Live hooks (mutara-greeter default + mutara_autologin=1 boot flag)..."
mkdir -p "${SQUASHFS_ROOT}/usr/share/initramfs-tools/scripts/casper-bottom" "${SQUASHFS_ROOT}/etc/initramfs-tools/hooks"

cat > "${SQUASHFS_ROOT}/etc/initramfs-tools/hooks/mutara-plymouth-label" <<'EOF'
#!/bin/sh
PREREQ="plymouth"
prereqs() { echo "$PREREQ"; }
case "${1:-}" in
  prereqs) prereqs; exit 0 ;;
esac
. /usr/share/initramfs-tools/hook-functions
if [ ! -e "${DESTDIR}/usr/lib/x86_64-linux-gnu/plymouth/label-pango.so" ] && [ -f /usr/lib/x86_64-linux-gnu/plymouth/label-pango.so ]; then
  copy_exec /usr/lib/x86_64-linux-gnu/plymouth/label-pango.so /usr/lib/x86_64-linux-gnu/plymouth/
fi
if [ ! -e "${DESTDIR}/usr/lib/x86_64-linux-gnu/plymouth/label.so" ] && [ -f /usr/lib/x86_64-linux-gnu/plymouth/label.so ]; then
  copy_exec /usr/lib/x86_64-linux-gnu/plymouth/label.so /usr/lib/x86_64-linux-gnu/plymouth/
fi
EOF
chmod 0755 "${SQUASHFS_ROOT}/etc/initramfs-tools/hooks/mutara-plymouth-label"

cat > "${SQUASHFS_ROOT}/usr/share/initramfs-tools/scripts/casper-bottom/99mutara_live" <<'EOF'
#!/bin/sh
PREREQ=""
DESCRIPTION="Configuring MutaraOS Live user, Zsh shell, and Mutara Greeter..."
prereqs() { echo "$PREREQ"; }
case "${1:-}" in
  prereqs) prereqs; exit 0 ;;
esac
. /scripts/casper-functions
load_confmodule 2>/dev/null || true
log_begin_msg "$DESCRIPTION"

LIVE_USER="${USERNAME:-mutara}"
LIVE_FULL="${USERFULLNAME:-Mutara Live User}"

if ! chroot /root id -u "$LIVE_USER" >/dev/null 2>&1; then
  chroot /root useradd -m -u 1000 -s /usr/bin/zsh -c "$LIVE_FULL" "$LIVE_USER" || true
fi
chroot /root usermod -s /usr/bin/zsh "$LIVE_USER" >/dev/null 2>&1 || true
cp -a /root/etc/skel/. "/root/home/$LIVE_USER/" 2>/dev/null || true

for grp in adm audio bluetooth cdrom sudo dip netdev plugdev render video lpadmin nopasswdlogin; do
  if chroot /root getent group "$grp" >/dev/null 2>&1; then
    chroot /root usermod -aG "$grp" "$LIVE_USER" >/dev/null 2>&1 || true
  fi
done

chroot /root passwd -d "$LIVE_USER" >/dev/null 2>&1 || true

if [ -d /root/etc/sudoers.d ]; then
  echo "${LIVE_USER} ALL=(ALL) NOPASSWD: ALL" > /root/etc/sudoers.d/casper
  chmod 0440 /root/etc/sudoers.d/casper
fi

mkdir -p "/root/home/$LIVE_USER/Desktop"
if [ -f /root/etc/skel/Desktop/install-mutara-os.desktop ]; then
  cp -f /root/etc/skel/Desktop/install-mutara-os.desktop "/root/home/$LIVE_USER/Desktop/install-mutara-os.desktop"
  chmod 0755 "/root/home/$LIVE_USER/Desktop/install-mutara-os.desktop"
fi

chroot /root chown -R "$LIVE_USER:$LIVE_USER" "/home/$LIVE_USER"

# Enforce Mutara Greeter by default on Live ISO (stripping Casper's stock autologin unless mutara_autologin=1)
if [ -d /root/etc/lightdm ]; then
  mkdir -p /root/etc/lightdm/lightdm.conf.d
  rm -f /root/etc/lightdm/lightdm.conf.d/*casper*.conf /root/etc/lightdm/lightdm.conf.d/*autologin*.conf
  if [ -f /root/etc/lightdm/lightdm.conf ]; then
    sed -i '/^autologin-user=/d; /^autologin-user-timeout=/d; /^autologin-session=/d' /root/etc/lightdm/lightdm.conf || true
  fi
  if grep -qw "mutara_autologin=1" /proc/cmdline; then
    cat > /root/etc/lightdm/lightdm.conf.d/99-casper-live-autologin.conf <<AUTOLOGIN_EOF
[Seat:*]
allow-guest=false
autologin-guest=false
autologin-user=$LIVE_USER
autologin-user-timeout=0
autologin-session=xfce
user-session=xfce
greeter-session=mutara-greeter
AUTOLOGIN_EOF
    chmod 0644 /root/etc/lightdm/lightdm.conf.d/99-casper-live-autologin.conf
  fi
fi

log_end_msg
EOF
chmod 0755 "${SQUASHFS_ROOT}/usr/share/initramfs-tools/scripts/casper-bottom/99mutara_live"

# Symlink any fallback XFCE backdrop images to MutaraOS Slate wallpaper so any RandR monitor connector uses Mutara wallpaper
for bdir in "${SQUASHFS_ROOT}/usr/share/backgrounds/xfce" "${SQUASHFS_ROOT}/usr/share/xfce4/backdrops"; do
  if [[ -d "${bdir}" ]]; then
    for img in "${bdir}"/*.{png,jpg,jpeg,svg}; do
      [[ -e "${img}" || -L "${img}" ]] || continue
      ln -sf /usr/share/backgrounds/mutara/mutara-slate-1080p.png "${img}"
    done
  fi
done

trap 'cleanup_chroot_mounts "${SQUASHFS_ROOT}"' EXIT INT TERM
enter_chroot_mounts "${SQUASHFS_ROOT}"

log_info "4/6 Activating Plymouth/LightDM alternatives, icon caches, and regenerating initramfs..."
chroot "${SQUASHFS_ROOT}" /bin/bash -euxo pipefail <<'CHROOT_DESIGN_EOF'
export DEBIAN_FRONTEND=noninteractive
export HOME=/root
export TMPDIR=/tmp
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export LC_ALL=C.UTF-8

# Remove any build-time human user >= 1000 and normalize root ownership
for u in $(awk -F: '$3 >= 1000 && $3 < 60000 {print $1}' /etc/passwd); do
  userdel -rf "$u" 2>/dev/null || true
done
find / -xdev \( -uid 1000 -o -gid 1000 \) -exec chown -h root:root {} + || true

# Keep /var/lib/locales/supported.d lean (en_US.UTF-8 + id_ID.UTF-8) so Calamares locale-gen runs in seconds on Celeron N4020
rm -f /var/lib/locales/supported.d/*
printf 'en_US.UTF-8 UTF-8\nid_ID.UTF-8 UTF-8\n' > /var/lib/locales/supported.d/local
/usr/sbin/locale-gen en_US.UTF-8 id_ID.UTF-8

# Pin xdg-desktop-portal-gtk for XFCE so native GTK file/folder choosers never crash via xdg-desktop-portal-gnome
if [ -f /usr/share/xdg-desktop-portal/portals/gtk.portal ]; then
  sed -i 's|^UseIn=.*|UseIn=gnome;xfce;|' /usr/share/xdg-desktop-portal/portals/gtk.portal
fi

# Update icon, desktop & system-wide dconf dark-mode caches
gtk-update-icon-cache -f -t /usr/share/icons/Mutara-Icons || true
update-desktop-database /usr/share/applications || true
if command -v dconf >/dev/null 2>&1; then
  dconf update || true
fi

# Set MutaraOS Plymouth boot & shutdown theme
update-alternatives --install /usr/share/plymouth/themes/default.plymouth default.plymouth /usr/share/plymouth/themes/mutara-os/mutara-os.plymouth 300
update-alternatives --set default.plymouth /usr/share/plymouth/themes/mutara-os/mutara-os.plymouth

# Set Mutara Native GTK3 LightDM Greeter + PAM nopasswdlogin for Live session
update-alternatives --install /usr/share/xgreeters/lightdm-greeter.desktop lightdm-greeter /usr/share/xgreeters/mutara-greeter.desktop 300
update-alternatives --set lightdm-greeter /usr/share/xgreeters/mutara-greeter.desktop

groupadd -r nopasswdlogin 2>/dev/null || true
if [ -f /etc/pam.d/lightdm ] && ! grep -q 'pam_succeed_if.so user ingroup nopasswdlogin' /etc/pam.d/lightdm; then
  sed -i '/^@include common-auth$/i auth      sufficient pam_succeed_if.so user ingroup nopasswdlogin' /etc/pam.d/lightdm
fi

# Enforce iwd wireless backend and mask wpa_supplicant to prevent RTL8821CE PCIe DMA lockups
if [ -f /lib/systemd/system/iwd.service ] || [ -f /usr/lib/systemd/system/iwd.service ]; then
  systemctl enable iwd.service || true
fi
systemctl disable wpa_supplicant.service 2>/dev/null || true
ln -sf /dev/null /etc/systemd/system/wpa_supplicant.service
ln -sf /dev/null /etc/systemd/system/dbus-fi.w1.wpa_supplicant1.service

# Rebuild initramfs for all installed kernels so Plymouth + Casper hooks + rtw88 modprobe/firmware take effect on boot
for kver in $(ls -1 /lib/modules | sort -V); do
  update-initramfs -c -k "${kver}" || update-initramfs -u -k "${kver}"
done
CHROOT_DESIGN_EOF

log_info "5/6 Copying regenerated kernel & initrd into Live ISO casper/ and sanitizing rootfs..."
cleanup_chroot_mounts "${SQUASHFS_ROOT}"
trap - EXIT INT TERM

LATEST_KVER="$(ls -1 "${SQUASHFS_ROOT}/lib/modules" | sort -V | tail -n 1)"
[[ -n "${LATEST_KVER}" ]] || { log_err "No kernel modules found in squashfs-root/lib/modules!"; exit 1; }
if [[ -f "${SQUASHFS_ROOT}/boot/vmlinuz-${LATEST_KVER}" ]]; then
  cp -f "${SQUASHFS_ROOT}/boot/vmlinuz-${LATEST_KVER}" "${ISO_EXTRACT}/casper/vmlinuz"
fi
cp -f "${SQUASHFS_ROOT}/boot/initrd.img-${LATEST_KVER}" "${ISO_EXTRACT}/casper/initrd"

# Mask casper-md5check.service & zsysd.service and disable background printer-applet autostart
ln -sf /dev/null "${SQUASHFS_ROOT}/etc/systemd/system/casper-md5check.service"
ln -sf /dev/null "${SQUASHFS_ROOT}/etc/systemd/system/zsysd.service"
rm -f "${SQUASHFS_ROOT}/etc/xdg/autostart/print-applet.desktop"

# Final rootfs sanitization (Review Focus #5)
rm -rf "${SQUASHFS_ROOT}"/tmp/* "${SQUASHFS_ROOT}"/var/tmp/* "${SQUASHFS_ROOT}"/root/.cache "${SQUASHFS_ROOT}"/var/cache/apt/archives/*.deb "${SQUASHFS_ROOT}"/etc/ssh/ssh_host_*
find "${SQUASHFS_ROOT}/var/log" -type f -exec truncate -s 0 {} + 2>/dev/null || true
: > "${SQUASHFS_ROOT}/etc/machine-id"
if [[ -L "${SQUASHFS_ROOT}/var/lib/dbus/machine-id" || -f "${SQUASHFS_ROOT}/var/lib/dbus/machine-id" ]]; then
  ln -sf ../../../etc/machine-id "${SQUASHFS_ROOT}/var/lib/dbus/machine-id"
fi

log_info "6/6 Verifying zero active mounts and rootfs compliance..."
assert_no_active_mounts "${SQUASHFS_ROOT}"
log_info "Task 8a design rollout & initramfs rebuild complete (kernel=${LATEST_KVER})."

# Mutara Remote (`org.mutara.Remote`)

Suite akses jarak jauh ringan berbasis **Rust + GTK 4.6** untuk **MutaraOS** (Ubuntu 22.04 Jammy) dan distro Linux lainnya. Menyediakan tab **Host Control** bawaan agar layanan host (`mutara-remote-host`), auto-start saat login, kode pairing sekali pakai, izin perangkat, dan binding jaringan bisa dikelola langsung lewat GUI tanpa harus mengetik perintah di terminal.

Kompatibel 100% di level protokol jaringan (`banyux-remote/1`, `banyux-remote-pair/1`, `bdr-*` SPKI pinning, port `49420`) dengan aplikasi Android yang sudah ter-pair sebelumnya, serta otomatis memigrasikan identitas dan daftar perangkat lama dari `~/.config/banyux-desktop-remote` ke `~/.config/mutara-remote`.

## Fitur Utama

- **Host Control Tab**: Tombol **Start Remote**, **Stop Remote**, **Refresh**, switch **Auto-start on Login** (`systemd --user`), generator kode pairing 180 detik (otomatis menyalakan service bila mati), tombol **Copy IP** (Tailscale / Wi-Fi LAN), pengaturan izin (**Full Access** vs **Shell Only**), **Revoke**, serta **Save & Restart Service**.
- **Pure-Rust Terminal (`VtScreen` + Cairo)**: Emulator terminal VT/ANSI murni di Rust tanpa ketergantungan `libvte-2.91-gtk4` sehingga berjalan mulus di GTK `4.6.9`.
- **Desktop Mode Stream**: Tangkap layar X11 (`MIT-SHM` + `XDamage`), kompresi `DirtyTiles` + `Zstd` atau `OpenH264`, kontrol input `XTest`, clipboard manual, dan frame coalescing anti-antre di penerima UI.
- **File Transfer Terenkripsi**: Upload & download dengan `O_NOFOLLOW`, pembatas share root, anti-dotdir, dan verifikasi `SHA-256` (folder terima default `~/Downloads/MutaraRemote`).
- **Tampilan Mutara Slate Terpusat**: Mengikuti `/usr/share/mutara/design-system/tokens.css` (bisa dioverride via `MUTARA_TOKENS_CSS`) dengan fallback Slate embedded sehingga tampilan tetap konsisten baik di MutaraOS maupun distro Linux lain.

## Download Release (`.deb` / Tarball)

Paket rilis terbaru tersedia di **[GitHub Releases](https://github.com/muktiaji13/mutara-remote/releases/latest)**:
- `mutara-remote_0.3.0_amd64.deb` untuk MutaraOS / Ubuntu / Debian
- `mutara-remote-linux-amd64.tar.gz` dan `install.sh` untuk distro Linux `x86_64` lainnya
- `SHA256SUMS` dan `INSTALL.md`

```bash
curl -fsSLO https://github.com/muktiaji13/mutara-remote/releases/latest/download/install.sh
sudo bash install.sh
```

## Kompilasi & Instalasi dari Source

Dependensi runtime / build Ubuntu 22.04:
- `libgtk-4-dev`, `libopenh264-dev`, `libturbojpeg0-dev`, `libzstd-dev`, `libsecret-1-dev`
- `libx11-dev`, `libxext-dev`, `libxdamage-dev`, `libxfixes-dev`, `libxrandr-dev`, `libxtst-dev`

```bash
cargo build --release --locked -p mutara-remote-host --bins
cargo build --release --locked -p mutara-remote-client --bins --features gtk-ui
sudo bash scripts/install.sh --prefix /usr
```

Untuk menyalakan layanan host lewat CLI atau `systemd --user`:

```bash
mutara-remote-host enable --all
systemctl --user import-environment DISPLAY XAUTHORITY WAYLAND_DISPLAY XDG_SESSION_TYPE DBUS_SESSION_BUS_ADDRESS
systemctl --user enable --now mutara-remote-host.service
mutara-remote-host status
```

## Lisensi

GPL-3.0-or-later (`Copyright (C) 2026 MutaraOS Contributors`).

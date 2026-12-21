# Mutara Files (`mutara-files` / `org.mutara.FileManager`)

**Mutara Files** (`v0.3.0`) adalah file manager desktop native **Rust + GTK 4** untuk **MutaraOS** yang dirancang oleh **Mukti**, terinspirasi dari alur kerja dual-pane KDE Dolphin dengan sistem desain terpusat **Mutara Slate Dark** yang ringan di perangkat hemat daya (termasuk laptop Intel Celeron N4020 4-8 GB RAM).

---

## Arsitektur CSS & Integrasi MutaraOS

> [!IMPORTANT]
> **DIRANCANG UNTUK EKOSISTEM MUTARA OS (`MutaraOS 0.3.0+ LTS Slate` berbasis Ubuntu 22.04 Jammy HWE).**
>
> - **Token Warna Terpusat (`tokens.css` + Embedded Fallback):** Secara default, `mutara-files` memuat token warna langsung dari `/usr/share/mutara/design-system/tokens.css` (atau override `$MUTARA_TOKENS_CSS`). Binary Rust juga menyertakan *compile-time fallback* (`FALLBACK_MUTARA_TOKENS_CSS` di `crates/files-ui/src/theme.rs`) sehingga tampilan **Mutara Slate Dark** tetap utuh dan konsisten meskipun dijalankan secara mandiri di distro Linux lain yang memiliki GTK 4 (`>= 4.6`).
> - **Integrasi Desktop MutaraOS:** Terhubung penuh dengan asosiasi MIME MutaraOS (termasuk peluncuran langsung aplikasi `.exe` / `.msi` lewat `mutara-wine` dan pembukaan terminal `kitty` lewat `F4`).

---

## Fitur Utama

- **Tampilan Ter-virtualisasi (`Icons`, `Compact`, `Details`):** Grid ikon penuh warna (`64 px` ikon/thumbnail + jumlah isi folder + ukuran byte), pemisah seleksi item yang bersih (tidak saling menempel), pembeda visual transparan untuk *hidden files* (`Ctrl+H`) dan item berstatus *Cut* (`Ctrl+X`), serta *auto-select highlight* otomatis pada item yang baru di-*paste*.
- **Dual-Pane Split View (`F3`):** Dua panel independen lengkap dengan riwayat *Back/Forward* masing-masing, perpindahan fokus `Tab`, *drag-and-drop* lintas panel, serta pintasan cepat **Copy ke Split (`F5`)** dan **Move ke Split (`F6`)**.
- **Thumbnail, Media & Metadata Freedesktop:**
  - Pratinjau halaman pertama PDF (`pdftoppm`) dan frame video (`ffmpeg`) dengan cache SQLite LRU terbatas.
  - Inspeksi codec, resolusi, dan durasi audio/video (`ffprobe`).
  - Dukungan atribut `xattr` + SQLite WAL untuk **5-Star Rating** (`user.baloo.rating`), **Tags** (`user.xdg.tags`), dan **Comment** (`user.xdg.comment`).
- **Pencarian Asinkron Multi-Backend (`Ctrl+F`):** Pemindaian direktori non-blocking, indeks SQLite *on-demand* (tanpa daemon latar belakang), integrasi `plocate`/`locate` opsional, pencarian isi teks (*grep*), serta filter Tag/Rating.
- **Arsip Multi-Format Aman:** Buat, pratinjau, dan ekstrak `.zip`, `.tar`, `.tar.gz`, `.tar.zst`, `.tar.xz`, dan `.7z` di background lengkap dengan proteksi anti *Zip-Slip* dan anti *symlink traversal* (`O_NOFOLLOW`).
- **Partisi Penyimpanan & Jaringan GVFS:** Menampilkan partisi sistem/eksternal dengan indikator kapasitas, mendukung mount `sftp://`, `smb://`, `ftp://`, dan `davs://` lewat GVFS, serta integrasi Freedesktop Trash dengan fitur *Restore*.

---

## Persyaratan Sistem

- Sesi desktop Linux (X11 atau Wayland) sebagai user non-root
- **GTK 4** (`>= 4.6`), **GLib/GIO** (`>= 2.72`), **GDK-Pixbuf** (`>= 2.42`), **SQLite 3**
- Backend opsional: `libarchive-tools` (`bsdtar`), `7zip` / `p7zip-full`, `ffmpeg`, `poppler-utils` (`pdftoppm`), `xdg-utils`

### Instalasi Dependensi Build (MutaraOS / Ubuntu 22.04+):

```bash
sudo apt update
sudo apt install -y build-essential pkg-config libgtk-4-dev librsvg2-common dpkg-dev libarchive-tools xdg-utils cargo rustc
```

---

## Cara Build, Pasang & Hapus

### 1. Build Binary Release
```bash
git clone git@github.com:muktiaji13/mutara-files.git
cd mutara-files
nice -n 10 env CARGO_BUILD_JOBS=2 cargo build --release --locked -p mutara-files
./target/release/mutara-files --doctor
```

### 2. Pasang ke User (`~/.local`) atau Sistem (`/usr`)
```bash
# Pasang untuk user saat ini (~/.local):
./scripts/install.sh

# Atau bangun & pasang paket .deb sistem:
./scripts/build-deb.sh
sudo apt install -y ./dist/mutara-files_0.3.0_amd64.deb
```

### 3. Uninstall
```bash
./scripts/uninstall.sh
# Opsional: hapus juga konfigurasi, database metadata, dan cache thumbnail user
./scripts/uninstall.sh --purge-user-data
```

---

## Lisensi

Kode sumber dilisensikan di bawah **GPL-3.0-or-later** (`LICENSE`).

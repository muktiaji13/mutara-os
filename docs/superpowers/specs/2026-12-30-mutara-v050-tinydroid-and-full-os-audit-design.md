# MutaraOS v0.5.0 Design & Forensic Audit: Dual Android Runtime (TinyDroid + Waydroid) dan Perbaikan Menyeluruh OS & Aplikasi

**Tanggal:** 2026-12-30  
**Target Sistem:** MutaraOS LTS (`Ubuntu 22.04.5 HWE`, `amd64`, `XFCE 4.16` + Mutara Slate/Glass Design System)  
**Referensi Perangkat Uji:** ASUS VivoBook (`Intel Celeron N4020`, `1366x768`, `8 GB RAM`, `Intel UHD 600`, `NVMe SSD + SATA HDD`)

---

## 1. Tujuan, Filosofi, dan Batasan (Goals & Anti-Goals)

### 1.1 Latar Belakang (Why)
MutaraOS v0.4.0 sudah memiliki fondasi arsitektur yang ringan dan tampilan Slate/Frosted Glass yang khas. Namun dalam pemakaian harian nyata di laptop berdaya rendah (`1366x768`), masih ditemukan sejumlah bug fungsional dan celah UX/UI yang mengganggu kenyamanan:
1. **Runtime Android (`.apk`):** `Waydroid` memakan `2.3 GB` penyimpanan SSD dan `~650-1,100 MiB` RAM saat aktif, serta gagal menjalankan APK `arm64-v8a` murni tanpa modifikasi tambahan. Sementara hasil benchmark langsung `TinyDroid v0.11.5` di laptop target terbukti hanya memakan `116 MB` disk, `5.6-39.1 MiB` RAM kernel (`PSS`), cold-boot `0.26-2.19 detik`, dan sudah memiliki JIT translator `arm64-v8a -> x86_64` bawaan.
2. **Bug Dialog & Deteksi Palsu di Aplikasi Mutara:** Tombol `Install .deb` di `Mutara App Center` menutup dialog pilih file sendiri dalam `< 1 detik`; kartu toolchain `Flutter` di `Mutara Control Center` berstatus `Installed` padahal `flutter` belum terpasang; tidak ada tombol `Uninstall` untuk pack modular; dan URL repo APT `apt.mutaras.my.id` belum tersinkron di kode `Mutara App Center`.
3. **Kualitas Visual Dialog Sistem, KDE Dolphin, dan Terminal Kitty:** Dialog pilih file/folder dibajak oleh `xdg-desktop-portal-gnome` (`libadwaita` GNOME 42 yang belang di XFCE) ditambah bug CSS `treeview.view:hover`; KDE Dolphin kehilangan tooltip sisa penyimpanan pada bagian `Devices` (`root`, `banyux_os`), memiliki bar kapasitas yang nyaris tak terlihat (`1.03:1` kontras), serta belum memakai engine widget `Breeze` yang membuat Dolphin di NyArch Linux terlihat jauh lebih rapi; dan terminal `kitty` belum memiliki tab bar modern, logo grafis `fastfetch`, maupun fitur interaktif shell ala NyArch Linux.

### 1.2 Goals
- Menjadikan **TinyDroid** sebagai runner `.apk` ringan utama (mirip cara kerja Wine untuk `.exe`) dengan **native X11 window client C11 + GTK3 (`mutara-tinydroid-view`)** tanpa membuka browser, sekaligus **mempertahankan Waydroid** sebagai kartu dan tombol instalasi terpisah untuk kebutuhan Full Android 13 / Google Play Services (`GApps`).
- Memperbaiki seluruh bug fungsional, false-positive status toolchain (termasuk pemisahan paket `Flutter SDK` asli dari `C/C++ & CMake Build Tools`), kebocoran CPU polling `mutara-osd`, serta pemotongan layout pada resolusi `1366x768` di seluruh 7 aplikasi Mutara.
- Mengangkat kualitas visual dan UX **File/Folder Chooser**, **KDE Dolphin** (termasuk tooltip kapasitas disk saat hover `root` / `banyux_os`), dan **terminal `kitty` + Zsh** agar setara atau melampaui kenyamanan NyArch Linux dengan palet warna Mutara Slate/Glass yang konsisten.

### 1.3 Non-Goals & Anti-Goals
- **Tidak menghapus fitur Waydroid:** Waydroid tetap dipertahankan dengan tombol instalasi, start/stop, dan uninstall yang terpisah penuh dari TinyDroid.
- **Tidak membundel binary `tinydroid` di dalam file ISO publik `mutara-os` atau paket `.deb` APT publik:** Sesuai lisensi `PolyForm Noncommercial 1.0.0`, binary TinyDroid dipasang secara *on-demand* untuk pemakaian pribadi ke sistem pengguna (melalui pengunduh rilis resmi GitHub atau arsip `.tar.xz` lokal) dan selalu dijalankan dengan flag `--no-telemetry` (`--no-stats`).
- **Tidak menambah daemon latar belakang saat boot:** Baik TinyDroid, Waydroid, Wine, Bluetooth, maupun Picom tetap `0 MB` saat mode default Solid Slate dan otomatis dimatikan saat mode `RAM Saver` diaktifkan.

---

## 2. Pilihan Pendekatan Arsitektur (Approaches)

### 2.1 Arsitektur Runtime Android (`.apk`): TinyDroid + Waydroid
1. **Pendekatan A1 (Direkomendasikan): Native C11/GTK3 Window Viewer (`mutara-tinydroid-view`) + Dual-Card Terpisah di Control Center**
   - Binary Linux `tinydroid v0.11.5` saat ini belum membuka window X11 sendiri dan merender layar melalui protokol WebSocket lokal (`--serve 127.0.0.1:PORT`, format 12-byte header RLE dirty-rect RGBA32 + audio PCM16 `48 kHz` + input teks `t`/`k`/`w`/`x`/`file`).
   - Kita membangun klien window X11 native ringan **`mutara-tinydroid-view`** (C11 + GTK3 + Cairo + `libpulse-simple`, ukuran RAM `~6 MiB`, tanpa browser) yang otomatis menyalakan `tinydroid --no-telemetry --net --serve 127.0.0.1:<ephemeral_port>` di loopback lokal dan menampilkannya sebagai jendela desktop MutaraOS asli (lengkap dengan border `Mutara-Glass`, bilah navigasi bawah `Back | Home | Keyboard | Rotate | Fullscreen`, audio, dan drag-and-drop `.apk`/file).
   - Di `Mutara Control Center -> Software & Updates -> Android (.apk)`, ditampilkan **dua kartu terpisah**:
     - **Kartu 1: `TinyDroid (.apk Lightweight Runner - Recommended)`** (`~116 MB` disk, `~14-45 MiB` total RAM termasuk window GTK3, `< 0.5s` start, support `arm64-v8a` bawaan).
     - **Kartu 2: `Waydroid (Full Android 13 Container / GApps)`** (`~2.3 GB` disk, `~700+ MiB` RAM, container LXC penuh + Weston/Cage X11).
   - *Kelebihan:* Hemat `~250-400 MiB` RAM dibanding membuka browser, terasa 100% seperti aplikasi desktop native (sama seperti Wine membuka `.exe`), dan user bebas memilih salah satu atau memasang keduanya.
2. **Pendekatan A2 (Ditolak): Membuka `tinydroid --serve` lewat Firefox/Chromium Kiosk**
   - Lebih cepat ditulis, tetapi memaksa Firefox/Chromium berjalan (`+250-400 MiB` RAM), sehingga menghancurkan keunggulan utama TinyDroid (`6-40 MiB` RAM).
3. **Pendekatan A3 (Ditolak): Menghapus Waydroid Sepenuhnya**
   - Menghilangkan opsi bagi pengguna yang benar-benar membutuhkan Google Play Services (`GApps`) atau container Android penuh, dan bertentangan dengan keputusan user.

### 2.2 Arsitektur Tampilan & UX KDE Dolphin + File Chooser
1. **Pendekatan B1 (Direkomendasikan): Engine Native `kde-style-breeze` (Gaya NyArch KDE) + Skema `kdeglobals` Mutara Lengkap + Hook Tooltip Kapasitas Disk + Murni `xdg-desktop-portal-gtk`**
   - Hasil inspeksi backup Arch di `/mnt/hdd/home/mukti/Backup_Arch_Mukti` serta repositori resmi `NyarchLinux/NyarchKDE` menunjukkan alasan utama Dolphin di NyArch terlihat jauh lebih rapi: NyArch memakai engine widget asli KDE **`Breeze`** (`kde-style-breeze`) dengan skema warna `kdeglobals` yang lengkap (`[Colors:Window]`, `[Colors:View]`, `[Colors:Header]`, `[Colors:Button]`, `[Colors:Selection]`, `[Colors:Tooltip]`, `[Colors:Complementary]`), bukan `Fusion` yang ditimpa ratusan baris QSS `qt5ct`.
   - Untuk mengatasi batasan binary Dolphin `21.12.3` Ubuntu Jammy yang hanya menampilkan `/` atau `/mnt/hdd` saat kursor diarahkan ke `Devices` (`root`, `banyux_os`), kita menyertakan pustaka hook super ringan `/usr/lib/mutara/libmutara-dolphin-places-tip.so` (~90 baris C++/Qt5 `QStorageInfo`, di-load khusus oleh wrapper `/usr/local/bin/dolphin`) yang otomatis mengubah tooltip mountpoint menjadi info kapasitas lengkap (`banyux_os (/mnt/hdd) - 221.3 GiB tersisa dari 458.0 GiB (52% terpakai)`).
   - Untuk dialog pilih file/folder sistem, kita mem-purge `xdg-desktop-portal-gnome`, mengunci routing XFCE ke `xdg-desktop-portal-gtk`, dan memperbaiki aturan CSS `filechooser` di GTK3 & GTK4.
2. **Pendekatan B2 (Ditolak): Bertahan di `qt5ct` `Fusion` + Tambal Sulam File `.qss`**
   - QSS tidak bisa menyentuh `KCapacityBar` (meteran free space Dolphin) maupun tooltip hardcoded `PlacesPanel`, dan membungkus widget dalam `QStyleSheetStyle` yang membuat highlight seleksi terlihat kaku.

### 2.3 Arsitektur Terminal `kitty` & Shell Zsh (Gaya NyArch Linux + Palet Mutara)
1. **Pendekatan C1 (Direkomendasikan): Upgrade Binary Resmi `kitty` Terbaru (`0.37+` di `/opt/kitty` atau `/usr/local`) + Konfigurasi Gaya NyArch (Logo Grafis `fastfetch`, `cursor_trail 1`, Slanted Top Tab Bar, Nerd Font, Zsh Autosuggestions & Syntax Highlighting)**
   - Paket `kitty` bawaan APT Ubuntu 22.04 tertahan di versi tahun 2021 (`0.21.2`) yang belum mendukung animasi kursor halus `cursor_trail 1` milik NyArch Linux dan memiliki rendering lawas.
   - Memasang bundle resmi `kitty` x86_64 (`~28 MB` terkompresi, berjalan native di Jammy `GLIBC 2.35`) memungkinkan kita mengaktifkan **`cursor_trail 1`**, tab bar `powerline` miring di bagian atas, logo PNG resolusi tinggi MutaraOS di dalam terminal lewat protokol gambar `fastfetch` (`"type": "kitty"` persis seperti NyArch), font `JetBrainsMono Nerd Font`, serta Zsh dengan `zsh-autosuggestions`, `zsh-syntax-highlighting`, menu Tab interaktif, dan tombol `Home`/`End`/`Ctrl+Backspace` yang berfungsi penuh.
2. **Pendekatan C2 (Alternatif Hemat Ukuran ISO): Tetap Memakai `kitty 0.21.2` APT Jammy dengan Perbaikan `kitty.conf` & Zsh**
   - Tidak menambah ukuran paket binary `kitty` baru, semua perbaikan tab bar, logo grafis `fastfetch`, Nerd Font, dan Zsh tetap jalan, tetapi **tanpa** fitur animasi kursor `cursor_trail 1`. *(Rekomendasi default: C1 jika selisih ~20 MB di ISO aman di bawah batas `< 2.00 GiB`, dengan fallback otomatis ke opsi valid jika versi `kitty < 0.37` terdeteksi).*

---

## 3. Spesifikasi Detail Dual-Runtime Android (`TinyDroid` + `Waydroid`)

### 3.1 Desain Tab `Android (.apk)` di `Mutara Control Center -> Software & Updates`

```text
+----------------------------------------------------------------------------------+
| [Updates (APT)] [Toolchains] [Kali-Sec] [Android (.apk)] [Windows (.exe)]        |
+----------------------------------------------------------------------------------+
| DEFAULT .APK HANDLER:  (o) TinyDroid Runner (Fast, 15-45 MB RAM)  ( ) Waydroid   |
+----------------------------------------------------------------------------------+
| 1. TinyDroid (.apk Lightweight Runner)                         [Installed / 0 MB]|
|    Wine-style single-process Android 11 (API 30) compatibility layer with        |
|    built-in ARM64 JIT and native Mutara GTK3 window (no browser, no telemetry).  |
|    Disk: ~116 MB  |  Active RAM: ~14-45 MiB  |  No GApps / No Root               |
|    [Launch Home]  [Run / Install .apk...]  [Stop Runner]  [Uninstall TinyDroid]  |
+----------------------------------------------------------------------------------+
| 2. Waydroid (Full Android 13 Container / Optional GApps)     [Not Installed]     |
|    Full LXC LineageOS 20 container inside Weston/Cage X11 window for apps        |
|    requiring full Android services or Google Play (GApps).                       |
|    Disk: ~2.3 GB  |  Active RAM: ~650-1,100 MiB                                  |
|    [Install Waydroid (Vanilla)]  [Install with GApps]                            |
+----------------------------------------------------------------------------------+
```

### 3.2 Komponen & Alur Kerja `TinyDroid` di MutaraOS
1. **Instalasi On-Demand Pribadi (`PackId::AndroidTinydroid` / `mutara-tinydroid install`):**
   - Jika arsip lokal tersedia (misal di `~/Projects/TinyDroid/tinydroid-v*-linux-x86_64.tar.xz` atau cache unduhan user), installer mengekstrak dan memverifikasi SHA-256; jika tidak ada, mengunduh rilis resmi Linux `x86_64` dari `https://github.com/zhinea/tinydroid/releases` ke `/opt/tinydroid` (atau `~/.local/share/tinydroid` untuk scope user) beserta file `LICENSE` dan `NOTICE` asli.
   - Tidak ada satu byte pun dari binary `tinydroid` yang dimasukkan ke dalam file ISO publik `mutara-os`.
2. **Wrapper `/usr/local/bin/mutara-tinydroid`:**
   - Sub-perintah: `status | launch | run-apk <file.apk> | stop | install | uninstall`.
   - Selalu menyertakan `--no-telemetry` (`--no-stats`), `--net`, `--locale id-ID`, `--share "${HOME}/Downloads"`, dan memilih port loopback acak yang bebas di `127.0.0.1` (bukan `0.0.0.0`, sehingga port WebSocket tidak pernah terekspos ke jaringan LAN!).
   - Terintegrasi dengan `mutara-profile apply ram-saver` (otomatis menghentikan proses `tinydroid` dan `mutara-tinydroid-view` saat mode hemat RAM diaktifkan).
3. **Native Window Client `/usr/bin/mutara-tinydroid-view` (`apps/mutara-tinydroid-view`, C11 + GTK3 + Cairo + `libpulse-simple`):**
   - Membuka koneksi WebSocket ke `ws://127.0.0.1:<port>/ws`.
   - Mendekode paket biner RLE dirty-rect RGBA32 langsung ke `cairo_image_surface_t` (`CAIRO_FORMAT_RGB24`) dengan skala proporsional tajam dan latensi `< 2 ms`, serta meneruskan paket audio PCM16 stereo `48 kHz` ke PulseAudio/PipeWire ketika suara aktif.
   - Meneruskan klik/drag kursor (`t 0/2/1 x y`), scroll touchpad/mouse (`w x y dx dy`), klik kanan -> tombol `Back` Android (`k 0 4 0`), clipboard teks/IME (`x <utf8>`), tombol keyboard fisik, serta drag-and-drop file `.apk` atau media dari Dolphin langsung ke layar aplikasi (`file <size> <name>` dalam potongan `32 KiB`).
   - Menyediakan bilah kontrol bawah tipis bergaya Mutara Slate (`Back`, `Home`, `Rotate`, `FPS: Dynamic/60`, `Open .apk`, `Fullscreen`) plus indikator RAM real-time di header/statusbar.
   - Ketika jendela `mutara-tinydroid-view` ditutup oleh user, proses `tinydroid` otomatis dihentikan bersih (`SIGTERM`), sehingga kembali ke **`0 MB` RAM**.
4. **Integrasi Double-Click `.apk` di Dolphin & Menu Aplikasi:**
   - `mutara-apk-launcher.desktop` (default handler untuk `application/vnd.android.package-archive`):
     - Jika `TinyDroid` terpasang (dan dipilih sebagai default), double-click file `.apk` apa pun di Dolphin langsung membukanya di jendela `mutara-tinydroid-view` dalam `< 0.5 detik`.
     - Jika hanya `Waydroid` yang terpasang, otomatis meneruskan ke `mutara-android install-apk`.
     - Jika keduanya belum terpasang, menampilkan notifikasi Frosted Glass dan membuka `Mutara Control Center -> Software & Updates -> Android (.apk)`.
   - Ditambahkan juga desktop action sekunder `"Install & Run in Waydroid"` pada menu klik kanan `.apk` di Dolphin agar pengguna yang memasang keduanya tetap bisa memilih target runtime per file `.apk`.

---

## 4. Hasil Audit Forensik Lengkap: Bug & Kekurangan di Seluruh Aplikasi Mutara & OS

Seluruh temuan di bawah ini sudah diverifikasi langsung ke kode sumber, proses aktif di sesi `:0`, dan disassembli binary paket Ubuntu 22.04.

### 4.1 Audit `Mutara App Center` (`apps/mutara-app-center`)

| ID | Tingkat | Gejala yang Terjadi | Akar Masalah di Kode (Root Cause) | Rencana Perbaikan |
| :--- | :--- | :--- | :--- | :--- |
| **AC-01** | **CRITICAL** | Klik tombol **`Install .deb`** memunculkan file manager `< 1 detik` lalu langsung hilang sendiri | Di `src/ui/mod.rs:924-950` (`choose_and_install_local_deb`), `let dialog = gtk4::FileChooserNative::new(...)` hanya disimpan di variabel lokal fungsi. Berbeda dari `gtk4::Window`, `GtkNativeDialog` tidak ditahan oleh daftar window global GTK4. Begitu fungsi selesai di baris `950`, Rust men-drop `dialog` dan mengirim `org.freedesktop.portal.Request.Close` ke D-Bus ~100ms setelah portal muncul. | Simpan instance aktif di `deb_chooser_hold: RefCell<Option<gtk4::FileChooserNative>>` pada `AppCenterController`, aktifkan `set_modal(true)` & `set_filter(&filter)`, dan baru lepaskan di dalam `connect_response`. |
| **AC-02** | **HIGH** | File `.deb` dari path portal FUSE (`/run/user/1000/doc/...`), symlink, atau argumen CLI relatif (`./paket.deb`) gagal diinstall | `pkexec mutara-appcenter-helper` berjalan sebagai `root` (`uid 0`) yang ditolak oleh mount FUSE milik user (`EACCES`); `parse_cli_args` (`src/app.rs:155`) tidak mengubah path relatif menjadi absolut; dan `validation.rs:219` menolak symlink sebelum kanonikalisasi sisi user. | Salin/stage file dari FUSE `/run/user/*` sebagai user biasa ke file reguler `0644` terverifikasi sebelum memanggil `pkexec`; resolusi argumen CLI lewat `cmdline.create_file_for_arg()`. |
| **AC-03** | **HIGH** | URL repo APT resmi masih split-brain (`muktiaji13.github.io/mutara-apt-repo` vs `apt.mutaras.my.id`) | `src/package/mutara.rs:22`, `src/bin/mutara-appcenter-helper.rs:167`, `src/ui/mod.rs:1425`, `src/ui/settings.rs:58`, dan `rootfs-overlay/etc/apt/sources.list.d/mutara.list` masih hardcoded ke URL GitHub Pages lama; selain itu `src/package/apt.rs:414` hanya mencocokkan substring `"mutara-apt-repo"` sehingga paket dari `apt.mutaras.my.id` salah dilabeli `"stable-main"`. | Jadikan `https://apt.mutaras.my.id` sebagai URL utama di seluruh konstanta, helper Polkit, dan `mutara.list`, serta kenali kedua nama host di `derive_apt_repo_label()` dan `load_index()`. |
| **AC-04** | **HIGH** | Status `"Update Available (0.3.3 -> 0.4.1)"` berulang tanpa henti pada instalasi tarball user-local | `detect_installed_mutara_binary()` (`mutara.rs:622`) membaca `~/.local/share/<pkg>/VERSION`, tetapi `install_extracted_bundle_to_prefix()` (`mutara.rs:818-928`) tidak pernah menulis file `VERSION` tersebut sehingga versi selalu jatuh kembali ke `fallback_version` (`0.3.3`). | Tulis `entry.version` secara atomik ke `~/.local/share/<pkg>/VERSION` saat instalasi user-local selesai, atau baca output `--version` binary. |
| **AC-05** | **HIGH** | Aplikasi resmi Mutara muncul ganda di tab `Installed`/`Updates` (`APT` + `Mutara Official`) dan klik `Remove` tidak benar-benar menghapus paket `/usr/bin` | `MutaraReleaseBackend` ikut mengklaim paket sistem `/usr/bin/*` (`dpkg`) sebagai milik backend tarball user-local, lalu `remove_user_local()` hanya menghapus `~/.local/bin/*` (0 file terhapus) sambil melapor `"Removed"`. | Batasi `MutaraReleaseBackend` khusus untuk instalasi `~/.local` (sembunyikan/nonaktifkan jika paket sudah dikelola oleh `BackendKind::Apt` di `/usr/bin`). |
| **AC-06** | **MEDIUM** | Ikon `Mutara App Center` di daftar katalognya sendiri tampil sebagai kotak huruf fallback `[ M ]` dan `mutara-pterodactyl` absen dari `OFFICIAL_MUTARA_APPS` | Ketidaksesuaian nama lookup ikon di katalog vs `Mutara-Icons`/`hicolor`, dan `mutara.rs:36-93` belum mendaftarkan `mutara-pterodactyl`. | Samakan nama ikon `org.mutara.AppCenter` / `mutara-app-center` di katalog + tema ikon, dan lengkapi entri `OFFICIAL_MUTARA_APPS`. |
| **AC-07** | **MEDIUM** | Topbar terhimpit (`"D..."`), label tombol `Fullscreen` tidak sinkron dengan `Alt+F11` WM, dialog hapus kepotong di `1366x768`, dan 2 kolom pencarian tidak sinkron | `topbar` menjejalkan 6 kontrol tanpa pembungkus responsif; `connect_fullscreened_notify` belum dipasang; `show_confirm_modal` (`widgets.rs:248`) tidak memakai `ScrolledWindow`; `quick_search` tetap muncul di atas `SearchView.entry`. | Sembunyikan `quick_search` saat berada di tab `Search`, pasang `connect_fullscreened_notify`, bungkus isi dialog konfirmasi dengan `ScrolledWindow` (`max_content_height(420)`), dan aktifkan pencarian live + filter backend yang akurat. |
| **AC-08** | **MEDIUM** | UI membeku 1-3 detik saat klik `Remove` dan patah-patah saat log `apt-get` panjang | `AptBackend::get_details` mem-parsing ulang indeks APT secara sinkron di main thread (`mod.rs:1349`), dan `QueueView` menggabung seluruh baris log ke satu `GtkLabel` setiap `40 ms`. | Pindahkan `get_details` ke worker thread dan ganti tampilan log antrean ke `GtkTextView` + `TextBuffer` incremental. |

---

### 4.2 Audit `Mutara Control Center` & `Mutara System Tuner` (`apps/mutara-control-center`)

| ID | Tingkat | Gejala yang Terjadi | Akar Masalah di Kode (Root Cause) | Rencana Perbaikan |
| :--- | :--- | :--- | :--- | :--- |
| **CC-01** | **CRITICAL** | Toolchain **`Flutter`** tertulis **`Installed`** padahal `flutter` dan `dart` sama sekali belum terpasang di laptop | Di `crates/mutara-tuner/src/sysadmin.rs:123, 193-201, 229`, `PackId::DevFlutter` berjudul `"Flutter & CMake Native Build Deps"`, tetapi hanya menginstall paket APT C++ (`clang, cmake, ninja-build, pkg-config, libgtk-3-dev, liblzma-dev`) dan `probe_binaries` hanya mengecek `&["clang", "cmake", "ninja"]` (bahkan `mutara-profile:576` hanya mengecek `cmake`). | **Pisahkan menjadi 2 kartu terpisah:**<br>1. `PackId::DevCppGtk` (**"C/C++ & GTK/CMake Native Build Tools"**) yang mengecek `clang, cmake, ninja, pkg-config` + header `libgtk-3-dev` & `liblzma-dev`.<br>2. `PackId::DevFlutter` (**"Flutter SDK & Dart Toolchain"**) yang benar-benar menginstall Flutter SDK stable Linux (`flutter` + `dart` ke `/opt/flutter` atau `~/.local/share/flutter` dengan symlink `/usr/local/bin/{flutter,dart}`) dan wajib mendeteksi binary `flutter` + `dart` yang dieksekusi nyata. |
| **CC-02** | **HIGH** | False-positive `"Installed"` pada pack lain (`DevRust`, `DevNode`, `DevPython`, CLI `Sec*`) & `DevAgy` gagal terdeteksi di `~/.gemini/bin` | - `DevRust` hanya cek `rustc, cargo` (melewatkan `rustup, cargo-clippy, rustfmt`) & `--no-modify-path` tidak mengekspor `~/.cargo/bin` ke `~/.profile`.<br>- `DevNode` hanya cek `node` (melewatkan `npm, npx` & cek versi `>= 20`).<br>- `DevPython` hanya cek `pipx` (melewatkan `pip3`, `python3-config`, modul `venv`).<br>- `DevAgy` tidak memasukkan `~/.gemini/bin` di `candidate_search_dirs()` (`software_updates.rs:133`), dan `Reinstall` langsung `exit 0`.<br>- `mutara-profile status` hanya cek 1 binary per pack keamanan; `SecAudit` belum mengaktifkan setcap `dumpcap` Wireshark non-root; `InstallPack` belum punya fallback `apt-get update` otomatis saat list APT kosong. | Perketat seluruh `probe_binaries` + cek versi/paket `dpkg -s`, tambahkan `~/.gemini/bin` dan pembacaan `$PATH` dengan cek bit executable (`0o111`), aktifkan capability `dumpcap` untuk grup `wireshark`, dan tambahkan auto `apt-get update` bila cache APT belum ada. |
| **CC-03** | **HIGH** | Tidak ada tombol **`Uninstall / Remove`** untuk pack toolchain, Kali-Sec, Waydroid, maupun Wine | `SysAdminCommand` (`sysadmin.rs:367`) dan `ui/pages/software_updates.rs:1295` hanya menyediakan `Install` / `Reinstall`. Begitu pack terpasang, user tidak bisa menghapusnya dari GUI. | Tambahkan `SysAdminCommand::UninstallPack(PackId)` di helper Polkit + tombol **`Uninstall`** dengan dialog konfirmasi ukuran ruang disk yang dibebaskan untuk setiap pack (termasuk opsi bersih-bersih `/var/lib/waydroid` `2.3 GB`). |
| **CC-04** | **MEDIUM** | Stutter `40-250 ms` setiap klik pindah sub-tab di `Software & Updates` & risiko hang pada mount jaringan | `collect_fast_software_snapshot()` (`software_updates.rs:141, 691`) memanggil `systemctl` / `pgrep` / script wrapper secara sinkron di GTK main thread setiap klik tab; `collect_mounted_volumes()` memanggil `statvfs` sinkron di main thread. | Jalankan kedua pembacaan status tersebut di background worker channel dan update badge UI secara non-blocking. |
| **CC-05** | **MEDIUM** | Pemotongan tombol & double-scrollbar pada layar laptop `1366x768` di 7 modul Control Center | - `Storage Analyzer` (`730px` min height) selalu memicu scrollbar ganda & belum punya tombol `"Choose Folder..."` (`SelectFolder`).<br>- `Task Manager` (`inspector_clamp` `PolicyType::Never`) memotong tombol `"End Process"` di bawah.<br>- `Startup Manager` (`1,032px` baris 10 tombol filter), `Settings` (kolom kanan `340px` + 7 tombol interval), `Backup & Recovery` (`1,040px` baris sumber), `Network Monitor`, dan `System Tuner` meluber di ukuran window standar (`860-1120px`). | Tambahkan `FlowBox` / wrap responsif pada baris filter, tambahkan tombol `"Choose Folder..."` di `Storage Analyzer`, izinkan scroll internal pada inspector `Task Manager` dan tab `System Tuner`, serta padatkan tinggi minimum agar 100% pas di `1366x768` (baik mode Top Bar maupun Dock). |
| **CC-06** | **MEDIUM** | Dialog `.apk` / `.exe` di Control Center belum `modal`, belum mengaktifkan filter default, dan gagal pada path portal FUSE | `software_updates.rs:788-873` tidak memanggil `set_modal(true)` / `set_filter(...)` dan mengabaikan file FUSE `/run/user/*/doc/*`. | Aktifkan `set_modal(true)`, `set_filter`, dan staging path non-lokal/FUSE yang sama seperti perbaikan App Center. |
| **CC-07** | **LOW** | Bug simpan Settings menimpa `theme`, ikon `.desktop` salah nama, dan versi `/etc/os-release` live masih `0.3.0` | `settings.rs:733` memaksa `candidate.theme = ThemePreference::Dark`; `.desktop` menulis `Icon=mutara-control-center` padahal file ikon bernama `org.mutara.ControlCenter`; `/etc/os-release` di host live belum tersinkron ke `0.4.0`/`0.5.0`; `backup_recovery.rs` masih menulis `"0.1.0"`. | Pertahankan `theme` asli saat simpan interval, samakan `Icon=org.mutara.ControlCenter` (+ alias symlink ikon), gunakan `env!("CARGO_PKG_VERSION")` di metadata backup, dan sinkronkan `/usr/lib/os-release`. |

---

### 4.3 Audit Dialog Pilih File/Folder (`xdg-desktop-portal` & GTK3/GTK4 `filechooser`)

| ID | Tingkat | Gejala yang Terjadi | Akar Masalah di Kode (Root Cause) | Rencana Perbaikan |
| :--- | :--- | :--- | :--- | :--- |
| **FC-01** | **CRITICAL** | Tampilan jendela pilih file/folder terlihat aneh, belang abu-coklat, dan border-nya rusak saat mode Solid Slate | `xdg-desktop-portal-gnome` (`PID 1948`, makan `39.6 MB` RAM) masih terinstall! Ubuntu 22.04 memakai `xdg-desktop-portal 1.14.4` (sebelum fitur `portals.conf` ada di 1.18) yang memilih file `.portal` berdasarkan `UseIn=`. Karena baik `gnome.portal` maupun `gtk.portal` tidak mencantumkan `xfce`, daemon memilih urutan abjad pertama yaitu **`gnome.portal` (`libadwaita` GNOME 42)** di atas XFCE! | Purge `xdg-desktop-portal-gnome*` di script base ISO, chroot build, dan live host; pastikan `xdg-desktop-portal` + `xdg-desktop-portal-gtk` wajib terpasang; tambahkan `xfce` ke `UseIn=gnome;xfce;` pada `gtk.portal` serta sertakan `xfce-portals.conf`. |
| **FC-02** | **HIGH** | Saat kursor masuk ke daftar file GTK3, **seluruh latar tabel berubah abu-abu terang**, baris terpilih terpecah kotak per kolom, dan tombol eject membengkak | Di `design-system/build-tokens.py`:<br>1. Baris `588`: `treeview.view:hover` mengenai seluruh widget tabel, bukan per baris.<br>2. Baris `572`: `placessidebar` dan `treeview.view` diberi warna `@bg_surface` yang sama persis tanpa kontras.<br>3. Baris `591`: `treeview.view:selected` memakai `border: 1px solid` yang di GTK3 digambar terpisah per sel kolom.<br>4. Baris `137`: `button { min-height: 34px; padding: 0 16px; }` merusak tombol kecil eject di `placessidebar` dan breadcrumb pathbar.<br>5. `build_gtk4_css()` belum punya aturan `filechooser` sama sekali. | Hapus `treeview.view:hover`, bedakan `placessidebar` (`@bg_surface` `#111827`) dari area daftar file (`@bg_primary` `#0B0F19`), ubah highlight baris terpilih menjadi blok utuh `@accent_primary` tanpa border per sel, perkecil `placessidebar button.sidebar-button` (`22x22px` transparan) & `.path-bar button`, dan tambahkan styling `filechooser` lengkap di GTK3 maupun GTK4. |

---

### 4.4 Audit KDE Dolphin (Perbandingan NyArch Linux vs MutaraOS)

| ID | Tingkat | Gejala yang Terjadi | Akar Masalah (Termasuk Disassembli Binary Dolphin `21.12.3`) | Rencana Perbaikan |
| :--- | :--- | :--- | :--- | :--- |
| **DL-01** | **HIGH** | Hover pada `root` atau `banyux_os` di sidebar `Devices` hanya memunculkan tulisan `/` atau `/mnt/hdd` tanpa info sisa penyimpanan, dan hover file biasa tidak menampilkan info ukuran/isi folder | 1. Disassembli `/usr/bin/dolphin` (`PlacesPanel::slotShowTooltip` di `0x7f630..0x7f76a`) membuktikan Dolphin `21.12.3` di Ubuntu 22.04 secara hardcoded hanya mengambil string path lokal (`QUrl::PreferLocalFile`) untuk `QToolTip::showText()`, meskipun data byte free/total sudah dihitung oleh `KIO::fileSystemFreeSpace()`.<br>2. `dolphinrc:13` menyetel `ShowToolTips=false`, mematikan kartu preview hover file/folder di panel utama. | 1. Bangun hook ringan `/usr/lib/mutara/libmutara-dolphin-places-tip.so` (C++17/Qt5 `QStorageInfo`, di-load hanya oleh `/usr/local/bin/dolphin`) yang memperkaya tooltip mountpoint di `Places` menjadi:<br>`banyux_os (/mnt/hdd)`<br>`221.3 GiB free of 458.0 GiB (52% used)`<br>2. Aktifkan `ShowToolTips=true` di `dolphinrc` agar hover file/folder di tampilan utama menampilkan kartu ukuran, jumlah isi, tanggal, dan pratinjau. |
| **DL-02** | **HIGH** | Warna & bentuk elemen UI Dolphin terasa kaku/kurang menyatu dibanding NyArch Linux, dan bar sisa kapasitas di bawah `root`/`banyux_os` serta kanan bawah nyaris tidak terlihat | 1. Di NyArch KDE (`NyarchLinux/NyarchKDE`), Dolphin memakai engine native **`kde-style-breeze`** (`widgetStyle=Breeze`) + skema warna `kdeglobals` lengkap. Di host MutaraOS saat ini `kde-style-breeze` belum terinstall (`style=Fusion`) dan QSS 290 baris membungkus widget menjadi kotak kaku.<br>2. Track kosong bar kapasitas 2px di `PlacesItemListWidget::paint` memakai `QPalette::Window.darker(120)` (`#0E1420` di atas `#111827` = kontras **`1.03:1` alias tidak terlihat!**), sementara `KCapacityBar` di kanan bawah mengabaikan `QProgressBar` QSS dan tampak seperti lubang hitam tenggelam. | Pasang `kde-style-breeze` sebagai engine widget Qt5 default (`widgetStyle=Breeze`), lengkapi seluruh grup `[Colors:*]` di `kdeglobals` & `Mutara-Slate-Dark.conf` dengan kontras terukur (`Window=#151E30`, `Base=#0B0F19`, `Highlight=#3B82F6` Electric Blue sehingga bar kapasitas di bawah `root`/`banyux_os` dan statusbar kanan bawah terlihat jelas dan tajam), serta rampingkan QSS agar delegasi halus `Breeze` bekerja optimal. |
| **DL-03** | **MEDIUM** | Ikon sidebar `Places` belang (`Home` & `Trash` putih terang, sedangkan `Desktop..Videos` dan `root`/`banyux_os` abu gelap pudar) dan ikon Dolphin di Dock terlalu gelap | `Mutara-Icons` hanya punya `user-home-symbolic` dan `user-trash-symbolic`. Saat Dolphin meminta `*-symbolic` `22px` untuk folder/disk lain, `KIconLoader` mengambil ikon `64px` `#243247` milik `Mutara-Icons` yang ketika diperkecil ke `22px` di atas `#151E30` menjadi gelap kusam. Ikon aplikasi `org.kde.dolphin.svg` juga hanya memakai gambar folder gelap biasa tanpa kartu badge. | Tambahkan satu set lengkap ikon simbolik `16px` tajam (`#E2E8F0`) untuk seluruh item `Places` & `Devices` di `svg_catalog.py`, dan buatkan ikon aplikasi khusus `org.kde.dolphin.svg` bergaya squircle Slate + folder aksen Electric Blue/Cyan agar kontras di Dock & Launchpad. |
| **DL-04** | **LOW** | Tekan `F4` muncul banner error biru `"Konsole is not installed"`, dan preview thumbnail video/folder belum aktif | Paket `konsole-kpart` belum dipasang (Dolphin butuh `konsolepart` untuk panel terminal bawah `F4`, berbeda dengan `Shift+F4` yang membuka `kitty`), dan `dolphinrc:27` membatasi `Plugins=imagethumbnail,jpegthumbnail,svgthumbnail`. | Tambahkan `ffmpegthumbs` + `kdegraphics-thumbnailers` dan aktifkan `directorythumbnail,ffmpegthumbs,windowsexethumbnail` di `dolphinrc`, serta pasang `konsole-kpart` ringan (atau ikat `F4` langsung ke `kitty` di folder aktif agar tidak pernah muncul error banner). |

---

### 4.5 Audit Terminal `kitty`, `.zshrc`, dan `fastfetch` (Perbandingan NyArch Linux)

| ID | Tingkat | Gejala yang Terjadi | Akar Masalah di Kode (Root Cause) | Rencana Perbaikan |
| :--- | :--- | :--- | :--- | :--- |
| **KT-01** | **MEDIUM** | Tampilan `kitty` terasa polos dibanding `kitty` di NyArch Linux, tab kedua berwarna abu-abu jadul di bawah, dan ada celah kosong di pinggir kanan/bawah | 1. `kitty.conf` (`build-tokens.py:1945-1991`) belum memiliki aturan `tab_bar_*` sama sekali (jatuh ke bar bawah `fade` abu-abu terang), memakai `placement_strategy top-left`, kursor beam tipis `1.0pt`, dan URL datar.<br>2. Paket APT Jammy masih `kitty 0.21.2` (2021) tanpa `cursor_trail 1`, dan font sistem belum menyertakan glyph Nerd Font (`JetBrainsMono Nerd Font`). | Upgrade `kitty` ke rilis resmi modern (`0.37+`, dengan guard kompatibilitas config) untuk mengaktifkan **`cursor_trail 1`** ala NyArch, tambahkan `JetBrainsMono Nerd Font`, pasang tab bar `powerline` slanted di bagian atas (`#2563EB` aktif / `#111827` nonaktif), `placement_strategy center`, `window_padding_width 10 14`, `cursor_beam_thickness 1.8`, dan `url_style curly`. |
| **KT-02** | **MEDIUM** | Saat buka terminal, sambutan `fastfetch` masih teks ASCII biasa dan ketik perintah di Zsh belum senyaman NyArch (tombol `Home`/`End` mencetak `~`, belum ada ghost-text saran perintah & warna sintaks) | NyArch menjalankan `fastfetch` dengan protokol gambar Kitty (`"type": "kitty"`, merender logo PNG tajam langsung di dalam terminal) dan memakai shell dengan autosuggestions + syntax highlighting. Di MutaraOS, `.zshrc` (`rootfs-overlay/etc/skel/.zshrc`) belum mengikat tombol `Home`/`End`/`Ctrl+Backspace`, belum mengaktifkan `menu select` pada Tab, belum punya badge Git branch & exit code, dan belum memuat `zsh-autosuggestions` + `zsh-syntax-highlighting`. | Render logo PNG vektor MutaraOS resolusi tinggi di `fastfetch` menggunakan Kitty Graphics Protocol (`type: "kitty"` dengan fallback ASCII bila di TTY/SSH), pasang paket ringan `zsh-autosuggestions` & `zsh-syntax-highlighting` (`0 MB` daemon, murni script Zsh), perbaiki keybinding `Home`/`End`/`Delete`/`Ctrl+Backspace`/history prefix search, dan gunakan warna token truecolor `#3B82F6` & `#06B6D4` + status Git pada prompt. |

---

### 4.6 Audit Desktop Shell (`mutara-osd`, `mutara-greeter`, XFCE, Paket Base)

| ID | Tingkat | Gejala yang Terjadi | Akar Masalah di Kode (Root Cause) | Rencana Perbaikan |
| :--- | :--- | :--- | :--- | :--- |
| **OS-01** | **HIGH** | Pemborosan CPU latar belakang di `mutara-osd`: polling ikon X11 `4.5x/detik` & fork `1,080` proses `nmcli` per jam saat idle | 1. `apps/mutara-osd/src/dock.c:703, 813` memanggil `mutara_x11_query_windows(..., load_icons=true)` setiap `220 ms` tanpa henti untuk membaca & men-scale ulang `_NET_WM_ICON` semua window.<br>2. `wifi_popup.c:21, 560, 1143` mem-fork 3 proses `nmcli` setiap `10 detik` selamanya walaupun popup Wi-Fi sedang tertutup. | 1. Update daftar window & cache ikon Dock **hanya** saat event X11 `PropertyNotify` (`_NET_CLIENT_LIST*`, `_NET_ACTIVE_WINDOW`) terjadi; timer `220 ms` cukup mengecek koordinat kursor untuk auto-hide.<br>2. Ganti polling `10 detik` `nmcli` dengan satu pipa event `nmcli monitor` (nol fork saat idle) dan hanya jalankan scan SSID ketika popup Wi-Fi dibuka. |
| **OS-02** | **MEDIUM** | Sudut popup OSD/Launchpad/Switcher sedikit bergerigi (`1-bit XShape`) & ada jeda tangkapan layar CPU walau `picom` Frosted Glass aktif | Berbeda dari `dock.c` yang mengecek compositor aktif, `main.c`, `wifi_popup.c`, `launchpad.c`, `switcher.c`, dan `workspace_overview.c` tetap memanggil `mutara_capture_frosted_backdrop()` (`XGetImage` + box-blur di CPU main thread) dan mask `1-bit A1` meskipun `picom` (`dual_kawase` GPU blur) sedang berjalan. | Deteksi `_NET_WM_CM_S0` (`is_x11_composited`): saat `picom` GLX aktif, gunakan alpha RGBA 32-bit anti-alias murni + GPU `dual_kawase` blur `picom` (`0 ms` jeda buka), dan simpan CPU blur + XShape sebagai fallback saat mode Solid Slate / VM XRender. |
| **OS-03** | **MEDIUM** | Mode `macOS Top + Dock` masih menginstall paket `plank` + `bamfdaemon` yang tidak dipakai, dan 75% sisi kiri Top Bar kosong melompong | `MutaraDock` sudah native C11 di dalam `mutara-osd` dan `mutara-profile:416` langsung mematikan `plank`, tetapi `config_ui.c:274` masih mengecek `/usr/bin/plank` sebagai penanda instalasi. Selain itu `mutara-profile:441` menghapus semua item di sisi kiri `xfce4-panel` pada mode `macos_dock`. | Gunakan marker `/var/lib/mutara/packs/macos-glass.installed` (atau aktifkan langsung tanpa unduh `plank`/`bamfdaemon`), tambahkan scroll 2-jari ganti halaman di Launchpad, dan tampilkan tombol ikon logo Mutara compact (`Applications` / Launchpad trigger) di pojok kiri atas Top Bar `28px`. |
| **OS-04** | **MEDIUM** | Muncul 2 aplikasi `"File Manager"` (Thunar + Dolphin), `notify-send` (`libnotify-bin`) absen di base chroot, laptop tidak otomatis terkunci aman saat tutup layar (suspend), dan path `/mnt/hdd/home/mukti` bocor di binary C | `thunar` belum di-purge/disembunyikan; `libnotify-bin` belum masuk `02-debloat-and-base.sh`; belum ada sleep-lock inhibitor yang aman dari bypass `Ctrl+Alt+F7` menuju `mutara-greeter`; `mutara-greeter/src/main.c` & `mutara-osd/src/launchpad.c` + `Makefile` masih menyimpan path hardcoded `/mnt/hdd/home/mukti/...`; dan binary lama di `~/.local/bin` menimpa `/usr/bin`. | Bersihkan/sembunyikan `thunar`, tambahkan `libnotify-bin` (+ indikator CapsLock di `mutara-greeter`), tanamkan `logind` `PrepareForSleep`/`Lock` inhibitor + X11 fullscreen grab shield langsung di dalam `mutara-osd` (`0` daemon tambahan, anti-bypass `Ctrl+Alt+F7` saat `dm-tool lock`), ganti path build `Makefile` ke `${BUILD_DIR:-./build}`, dan bersihkan binary duplikat usang di `~/.local/bin`. |

---

### 4.7 Audit Aplikasi Ekosistem Pendukung (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`)

1. **`apps/mutara-remote`:**
   - **Belum ada tombol `Browse...` / `Save As...` (`FileChooserNative`)** di tab Transfer (`transfer_view.rs:56-119`), memaksa ketik path manual (dan gagal untuk `~/`).
   - **Risiko kehabisan RAM (OOM) saat transfer file besar (`src/ui/mod.rs:1089, 1152`):** Membaca dan menampung seluruh file ke satu `Vec<u8>` di RAM alih-alih streaming chunk `64 KiB` ke disk.
   - **Bug servis host (`service_ctl.rs:254`, `mutara-remote-host.service:14`):** `stop_host_service()` mengirim `SIGKILL` ke PID dari `host.pid` tanpa memverifikasi `/proc/<pid>/exe` adalah `mutara-remote-host`; unit systemd memakai `WantedBy=default.target` sehingga menyala sebelum X11 `DISPLAY` siap saat login; perangkat HP yang *masuk* (`paired-client`) tercampur ke daftar laptop tujuan keluar; dan tab Transfer tidak otomatis terisi dari perangkat yang sudah di-pair.
2. **`apps/mutara-files` (Paket Opsional di APT Repo):**
   - **Kehilangan path folder saat sudah berjalan (`src/main.rs:348-425`):** Tidak memakai `HANDLES_COMMAND_LINE`, sehingga `mutara-files /tmp` ketika sudah ada jendela aktif justru membuang argumen `/tmp` dan menduplikasi jendela lama.
   - **UI Freeze & UX:** `"Index Home Directory"` berjalan sinkron di GTK main thread (beku 5-60 detik); dropdown tema index `1` (`"Mutara Dark (System)"`) salah terhubung ke `Light`; belum ada tombol `Browse...` folder picker pada dialog Extract/Search; dan tinggi default `750px` terpotong di layar `1366x768`.
3. **`apps/mutara-pterodactyl` (Paket Opsional di APT Repo):**
   - **Gagal load CSS di luar ISO MutaraOS (`src/ui.rs:24-58`):** Tidak punya fallback `@define-color` jika `/usr/share/mutara/design-system/mutara-gtk4.css` tidak ada.
   - **Hardcoded kredensial & bug systemd:** Menampilkan/menyalin username `"mukti"` & password `"mutara"` secara hardcoded di `src/ui.rs:463, 725`; salah mengartikan exit code `127` (command not found) sebagai `"Authentication cancelled"`; `StartLimitInterval` salah ditaruh di `[Service]` pada `pteroq.service` & `wings.service`; `do_start_wings` melapor sukses tanpa cek kesiapan konfigurasi/port; dan `tail_file_lines()` membaca seluruh file `laravel.log` ke RAM di main thread.

---

## 5. Rencana Tahapan Eksekusi (Phased Implementation Roadmap)

Agar perubahan besar ini terukur, aman terhadap suhu/RAM laptop, dan teruji penuh dengan TDD di setiap langkah:

1. **Fase 1 - Dual Android Runtime (`TinyDroid` + Native GTK3 Window Client `mutara-tinydroid-view` + Pemisahan Kartu `Waydroid`):**
   - Bangun `apps/mutara-tinydroid-view` (C11 + GTK3 + Cairo + `libpulse-simple`) + unit test dekoder RLE dirty-rect & protokol input.
   - Bangun `/usr/local/bin/mutara-tinydroid` (`--no-telemetry`, loopback-only port, integrasi `RAM Saver`) + `mutara-apk-launcher.desktop` (TinyDroid default, Waydroid klik kanan & kartu terpisah).
   - Update `Mutara Control Center -> Software & Updates -> Android (.apk)` menjadi 2 kartu independen (`TinyDroid Runner` & `Waydroid Container`) lengkap dengan tombol `Install`, `Launch`, `Run/Install .apk`, `Stop`, dan `Uninstall` masing-masing.
2. **Fase 2 - Perbaikan Dialog Pilih File/Folder (`xdg-desktop-portal-gtk` + GTK3/GTK4 `filechooser` CSS) & Fix `Mutara App Center`:**
   - Purge `xdg-desktop-portal-gnome`, kunci XFCE ke `xdg-desktop-portal-gtk`, dan perbaiki CSS `filechooser` GTK3/GTK4 di `design-system/build-tokens.py`.
   - Perbaiki bug `Install .deb` hilang `< 1 detik` (`deb_chooser_hold`), FUSE staging, URL `https://apt.mutaras.my.id`, penulisan `VERSION`, deduplikasi `APT` vs `Mutara`, responsivitas `1366x768`, dan async `Remove` / log `GtkTextView` di `mutara-app-center`.
3. **Fase 3 - Perbaikan Toolchain (`Flutter SDK` Terpisah + Akurasi Probe + Tombol `Uninstall`) & Responsivitas `1366x768` di `Mutara Control Center`:**
   - Pisahkan `DevCppGtk` dan `DevFlutter` (installer Flutter SDK asli), perbaiki probe seluruh pack + `UninstallPack`, pindahkan snapshot tab ke background thread, dan rapikan layout 7 modul agar bebas kepotong di `1366x768`.
4. **Fase 4 - Rework Visual & UX `KDE Dolphin` + `kitty` Terminal & Zsh (Standar NyArch Linux dengan Identitas Mutara Slate/Glass):**
   - Aktifkan `kde-style-breeze` + skema `kdeglobals` Mutara lengkap + kontras bar kapasitas `#3B82F6` + ikon simbolik Places lengkap + squircle Dolphin icon + `libmutara-dolphin-places-tip.so` (tooltip sisa kapasitas disk saat hover `root` / `banyux_os`) + thumbnailers & `F4` terminal.
   - Upgrade `kitty` (`cursor_trail 1`, slanted powerline top tab bar, `JetBrainsMono Nerd Font`) + logo grafis PNG `fastfetch` di dalam terminal + Zsh interaktif (`zsh-autosuggestions`, `zsh-syntax-highlighting`, `Home`/`End`, Git prompt).
5. **Fase 5 - Optimasi `mutara-osd`, `mutara-greeter`, Kebersihan Base OS & Perbaikan `mutara-remote` / `mutara-files` / `mutara-pterodactyl` + Paket OTA `mutara-desktop` di Repo APT:**
   - Hentikan polling `220 ms` X11 icon di `dock.c` & `1,080/jam` fork `nmcli` di `wifi_popup.c`, gunakan GPU blur `picom` langsung tanpa `1-bit XShape` saat composited, tambahkan `logind` sleep-lock shield anti-bypass VT7 di `mutara-osd`, lepas ketergantungan `plank`/`bamfdaemon`, bersihkan `thunar`, tambahkan `libnotify-bin`, dan perbaiki ketiga aplikasi opsional (`mutara-remote`, `mutara-files`, `mutara-pterodactyl`).
   - Kemas komponen shell/OS (`mutara-osd`, `mutara-tinydroid-view`, `mutara-tinydroid`, `libmutara-dolphin-places-tip.so`, `Mutara-Icons`, tema GTK/Breeze/Dolphin/Kitty, dan `/usr/lib/os-release`) ke dalam paket `.deb` terpisah **`mutara-desktop`** di `https://apt.mutaras.my.id` (`Recommends:` dari `mutara-control-center`) agar `mutara-control-center` tetap murni GTK4 dan seluruh instalasi v0.4.0 bisa upgrade penuh lewat APT tanpa wajib flash ulang ISO.

---

## 6. Keputusan Default yang Diambil Builder (Bisa Dikoreksi Sebelum Eksekusi)

1. **Waydroid di laptop live saat ini:** Tetap dibiarkan utuh (tidak dihapus otomatis); penghapusan hanya terjadi jika user sendiri menekan tombol `Uninstall Waydroid` baru di Control Center.
2. **Sumber paket TinyDroid di laptop live:** Saat memasang TinyDroid di laptop ini, installer memprioritaskan ekstraksi langsung dari arsip `/home/mukti/Projects/TinyDroid/tinydroid-v0.11.5-linux-x86_64.tar.xz` yang sudah ada agar instan tanpa kuota internet, lalu menggunakan unduhan GitHub Releases resmi jika arsip lokal tidak ditemukan.
3. **Distribusi OTA Komponen OS (`mutara-desktop` `.deb`):** Binary C/Qt/tema level OS (`mutara-tinydroid-view`, `mutara-osd`, `libmutara-dolphin-places-tip.so`, `Mutara-Icons`, tema Breeze/GTK/Kitty) dipaketkan ke `.deb` khusus **`mutara-desktop`** di `https://apt.mutaras.my.id` supaya upgrade OTA bersih via `apt upgrade` / `Mutara App Center` tanpa mencampur dependency GTK3/Qt5/PulseAudio ke dalam `.deb` `mutara-control-center`.
4. **Penguncian Layar Saat Tutup Laptop (Suspend Lock):** Diimplementasikan langsung di dalam daemon `mutara-osd` yang sudah berjalan (`logind` `PrepareForSleep` inhibitor + X11 input grab shield + `dm-tool lock` ke `mutara-greeter`) sehingga tidak menambah background daemon baru (`0` proses tambahan) dan aman dari celah `Ctrl+Alt+F7`.
5. **Terminal `kitty` & Shell:** Tetap menggunakan **Zsh** (bukan mengganti default shell ke Fish) tetapi dilengkapi `zsh-autosuggestions` + `zsh-syntax-highlighting` + menu Tab + logo grafis `fastfetch` + upgrade `kitty` modern (`cursor_trail 1`) sehingga rasa pemakaiannya setara NyArch Linux tanpa mematahkan kompatibilitas script POSIX/Bash/Zsh yang sudah ada.
6. **Panel `F4` di Dolphin:** Menekan `F4` atau `Shift + F4` di Dolphin diarahkan membuka `kitty` langsung di direktori aktif (atau memasang `konsole-kpart` ringan jika ingin panel terminal tertanam di dalam jendela Dolphin - default: buka `kitty` tanpa error banner kecuali `konsole-kpart` dipilih).
7. **Prosedur Eksekusi `sudo` & Rilis:** Perubahan level sistem (`/usr`, `apt`) di laptop live akan disiapkan dalam 1 script/command block bersih untuk dijalankan operator (tidak menjalankan `sudo` diam-diam), sementara build, unit/E2E test, dan sinkronisasi repo GitHub dikerjakan otomatis setelah spesifikasi ini di-ACC.

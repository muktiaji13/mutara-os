# Panduan Instalasi Mutara Remote

## 1. Instalasi via Paket `.deb` (Ubuntu 22.04 / MutaraOS)

```bash
sudo apt install -y ./mutara-remote_0.3.0_amd64.deb
```

## 2. Instalasi via Tarball Portabel

```bash
tar -xzf mutara-remote-linux-amd64.tar.gz
cd mutara-remote-0.3.0-linux-amd64
sudo bash scripts/install.sh --prefix /usr
```

## 3. Menjalankan Layanan Host Tanpa Ribet

1. Buka aplikasi **Mutara Remote** dari menu aplikasi (atau jalankan `mutara-remote-gtk`).
2. Pada tab **Host Control**, klik **Start Remote** untuk menyalakan host di port `49420`, atau nyalakan **Auto-start on Login**.
3. Jika sudah pernah pair di Android sebelumnya, konfigurasi lama di `~/.config/banyux-desktop-remote` otomatis termigrasi ke `~/.config/mutara-remote` sehingga HP bisa langsung menyambung lagi.
4. Untuk pair perangkat baru, klik **Generate Code** lalu masukkan endpoint Tailscale/Wi-Fi + kode tersebut di client.

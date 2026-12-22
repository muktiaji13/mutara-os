# Mutara App Center v0.3.0: Installation Guide

## System Requirements (`x86_64`)

1. **GTK 4 (`>= 4.6`)** + `librsvg2-common` (Ubuntu 22.04 Jammy / 24.04 Noble / Debian 12+ / MutaraOS)
2. **PolicyKit (`pkexec` / `polkitd`)** + desktop authentication agent
3. **`apt`** and **`curl`** (`ca-certificates`); optional `flatpak` if using Flathub

> Always launch `mutara-app-center` as a normal desktop user (never run the GUI directly with `sudo`).

## Installation Options

### 1. Debian / Ubuntu / MutaraOS (`.deb`)

```bash
sudo apt update
sudo apt install -y ./mutara-app-center_0.3.0_amd64.deb
```

### 2. Automated Script (`install.sh`)

```bash
curl -fsSLO https://github.com/muktiaji13/mutara-app-center/releases/latest/download/install.sh
chmod +x install.sh
sudo ./install.sh
```

### 3. Portable Archive (`.tar.gz`)

```bash
tar -xzf mutara-app-center-linux-amd64.tar.gz
cd mutara-app-center-0.3.0-linux-amd64
sudo ./install.sh
```

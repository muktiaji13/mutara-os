# Mutara Remote v0.3.0

- Added native **Host Control** default tab (`mutara-remote-gtk`) with Start/Stop Remote, Auto-start on Login (`systemd --user`), Tailscale/Wi-Fi IP copy, 180s Pairing Code generator (auto-starting daemon), device access toggles (`Full Access` vs `Shell Only`), device revocation, and bind/port policy saving.
- Replaced `libvte-2.91-gtk4` with a pure-Rust `VtScreen` + Cairo `VtTerminalWidget` so Mutara Remote runs natively on Ubuntu 22.04 GTK `4.6.9`.
- Aligned UI with MutaraOS centralized Slate Design System (`/usr/share/mutara/design-system/tokens.css` + embedded fallback).
- Added automatic legacy config, keypair, and paired-device migration from `banyux-desktop-remote` while preserving 100% network protocol compatibility (`banyux-remote/1`, `bdr-*` SPKI pinning, port `49420`).

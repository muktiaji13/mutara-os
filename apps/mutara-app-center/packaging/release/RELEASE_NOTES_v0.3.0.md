# Mutara App Center v0.3.0

Native Rust + GTK 4.6 application store and package manager built for **MutaraOS**.

## Highlights

- **Mutara Slate Design System:** Loads centralized `/usr/share/mutara/design-system/tokens.css` (with `$MUTARA_TOKENS_CSS` override and embedded Slate fallback), dark-first interface, strict `4px`/`8px` spacing grid, uniform `32px` controls, zero emojis.
- **Pure GTK 4.6 Windowing:** Dropped `libadwaita` dependency, native WM titlebar maximize/minimize/close + `F11` fullscreen, strictly non-propagating `PolicyType::Never` horizontal scrollers so long package names or VM screens never stretch or lock the window.
- **Hybrid Package Management:** Official Mutara APT repository (`mutara-apt-repo`), Ubuntu/Debian APT sources, GitHub Release fallback, optional Flatpak, and verified local `.deb` installer.
- **Jammy ABI Compatible:** Built for `GLIBC <= 2.35` and `libgtk-4-1 (>= 4.6)` so it runs natively on Ubuntu 22.04 LTS, Ubuntu 24.04 LTS, and MutaraOS.

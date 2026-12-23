# Security Policy

## Supported Versions

| Version | Base Distribution | Kernel Track | Supported |
| :--- | :--- | :--- | :--- |
| `0.4.x` | Ubuntu 22.04.5 LTS (Jammy) | Linux `6.8` HWE | Yes |
| `< 0.4.0` | Ubuntu 22.04.5 LTS (Jammy) | Linux `6.8` HWE | Upgrade to `0.4.0` |

---

## Security Architecture

- **Polkit Privilege Isolation:** GUI applications (`mutara-control-center`, `mutara-app-center`, `mutara-osd`) run unprivileged under the desktop user session. Root operations are isolated inside small, static-allowlist Polkit helper binaries (`/usr/libexec/mutara-sysadmin-helper`, `/usr/libexec/mutara-tuner-helper`, `/usr/libexec/mutara-appcenter-helper`) with sanitized environments (`PATH=/usr/sbin:/usr/bin:/sbin:/bin`).
- **Signed Package Delivery:** The official Mutara APT repository (`https://muktiaji13.github.io/mutara-apt-repo`) uses a dedicated GPG signing keyring (`/usr/share/keyrings/mutara-archive-keyring.gpg`) scoped via `signed-by=` in `/etc/apt/sources.list.d/mutara.list`.
- **Symlink & Temp-File Hardening:** User-session configuration writers (`mutara-profile`, `mutara-osd`, `mutara-control-center`) reject symlinked configuration targets before atomic `mktemp` + `rename` updates and avoid predictable `/tmp` filenames.
- **Image Hygiene Gate:** `scripts/05-pack-iso.sh` and `tests/test_rootfs_audit.sh` refuse to pack an ISO if any human UID `1000..59999` account, static `/etc/ssh/ssh_host_*_key`, non-empty `/etc/machine-id`, or residual bind mount exists in `squashfs-root` (unique SSH host keys are generated on first boot by `mutara-ssh-keygen.service`).

---

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for undisclosed privilege-escalation, Polkit helper, package-signing, or network-handling vulnerabilities.

Report security findings privately via:
- **GitHub Private Vulnerability Reporting:** Use the **Report a vulnerability** button under the repository's **Security** tab (`https://github.com/muktiaji13/mutara-os/security/advisories/new`), or
- **Email:** `theyogapratama87@gmail.com` with subject `[SECURITY] MutaraOS: <short summary>`.

Include affected component paths, reproduction steps or proof-of-concept input, and impact assessment. You can expect an initial acknowledgment within 72 hours.

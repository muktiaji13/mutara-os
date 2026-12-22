# Security Policy (`Mutara Remote`)

`Mutara Remote` (`org.mutara.Remote`) treats remote terminal execution, screen streaming, input injection, and file transfer as high-trust operations. Every build enforces the following non-negotiable security controls:

1. **Non-Root Execution Enforcement**: All binaries (`mutara-remote-host`, `mutara-remote`, `mutara-remote-gtk`) inspect `geteuid()` at startup and before network binds/connections, refusing execution immediately if `geteuid() == 0`. No root daemon, `setuid` helper, or stored `sudo` password exists anywhere in the project.
2. **Disabled by Default & Narrow Network Binding**: Installation scripts, `.deb` packages, and Arch `PKGBUILD` recipes never enable or start `mutara-remote-host.service` and never modify firewall rules (`ufw`, `iptables`, `nftables`). By default, `validate_bind_addrs` rejects wildcard binds (`0.0.0.0` / `::`) unless `allow_all_interfaces = true` is explicitly configured.
3. **Mutual TLS 1.3 + Ed25519 SPKI SHA-256 Pinning**: Sessions reject unauthenticated or non-self-signed certificates, enforce `TLS 1.3` only (`ALPN = "banyux-remote/1"`), verify explicit Ed25519 certificate signatures, and pin `bdr-<16_hex>` / full 64-hex SHA-256 SubjectPublicKeyInfo digests on both client and host.
4. **MITM-Resistant TLS Exporter Pairing**: Single-use `180s` pairing codes (`XXXX-XXXX`) never cross the wire in cleartext. Proofs bind the code via `HMAC-SHA256` to `RFC 8446` TLS 1.3 Keying Material Exporter (`"EXPORTER-banyux-pair-v1"`) and both peers' SPKI hashes, combined with a 6-character SAS verification code, per-IP rate limiting (`5 attempts / 60s`), ticket burn after 5 failures, and mandatory host-owner approval.
5. **Live Trust Revocation & Permission Isolation**: Each paired device carries a `PermissionsMask` (`SHELL`, `DESKTOP_VIEW`, `DESKTOP_INPUT`, `FILE_READ`, `FILE_WRITE`, `CLIPBOARD`). Revocations and permission reductions apply instantaneously over local `host.sock` (`0600` + `SO_PEERCRED`) and close unauthorized channels within `< 250 ms`.
6. **Symlink-Proof `O_NOFOLLOW` File Transfer Sandbox**: All uploads and downloads traverse directory components step-by-step using `openat(..., O_RDONLY | O_DIRECTORY | O_NOFOLLOW)`, block sensitive dotdirs (`.ssh`, `.gnupg`, `.pki`, keyrings, `mutara-remote`, `banyux-desktop-remote`), cap frame headers strictly at `2 MiB` before allocation, and verify end-to-end SHA-256 digests before atomic `renameat2(..., RENAME_NOREPLACE)` finalization.

## Supported Versions

| Version | Supported | Notes |
| --- | --- | --- |
| `0.3.x` | Yes | MutaraOS Jammy (GTK 4.6) release with pure-Rust `VtScreen` + Host Control GUI |

## Reporting a Vulnerability

Please report suspected security vulnerabilities privately via GitHub Security Advisories at `https://github.com/muktiaji13/mutara-remote/security` with:
- Component (`remote-core`, `remote-backends`, `mutara-remote-host`, `mutara-remote`, or `mutara-remote-gtk`) and commit hash.
- Exact reproduction steps and threat scenario.
- Observed impact against the Mutara Remote security boundaries.

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::RemoteError;
use crate::fs_safe::{read_regular_file_nofollow, write_regular_file_atomic};
use crate::permissions::PermissionsMask;
use crate::transport::TrustedPeerSet;
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::{Arc, RwLock};

pub const CONFIG_SCHEMA_VERSION: u32 = 1;
pub const DEFAULT_PORT: u16 = 49420;

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct HostConfig {
    pub schema_version: u32,
    pub device_name: String,
    pub remote_access_enabled: bool,
    pub bind_addresses: Vec<String>,
    pub allow_all_interfaces: bool,
    pub default_port: u16,
    pub allow_desktop_when_locked: bool,
    pub receive_dir: Option<PathBuf>,
    pub allowed_share_dirs: Vec<PathBuf>,
}

fn default_hostname() -> String {
    if let Ok(env_host) = std::env::var("HOSTNAME") {
        let trimmed = env_host.trim();
        if !trimmed.is_empty() {
            return trimmed.to_string();
        }
    }
    if let Ok(raw) = std::fs::read_to_string("/etc/hostname") {
        let trimmed = raw.trim();
        if !trimmed.is_empty() {
            return trimmed.to_string();
        }
    }
    "Mutara-Host".to_string()
}

impl Default for HostConfig {
    fn default() -> Self {
        Self {
            schema_version: CONFIG_SCHEMA_VERSION,
            device_name: default_hostname(),
            remote_access_enabled: false,
            bind_addresses: vec![format!("127.0.0.1:{DEFAULT_PORT}")],
            allow_all_interfaces: false,
            default_port: DEFAULT_PORT,
            allow_desktop_when_locked: true,
            receive_dir: None,
            allowed_share_dirs: Vec::new(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct TrustedDeviceRecord {
    pub device_id: String,
    pub name: String,
    pub spki_sha256: String,
    pub paired_at_unix: u64,
    pub revoked: bool,
    #[serde(default)]
    pub last_addresses: Vec<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
struct DevicesFile {
    pub schema_version: u32,
    #[serde(default)]
    pub devices: Vec<TrustedDeviceRecord>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
struct PermissionsFile {
    pub schema_version: u32,
    #[serde(default)]
    pub grants: BTreeMap<String, PermissionsMask>,
}

struct StoreInner {
    dir: PathBuf,
    host_config: HostConfig,
    devices: Vec<TrustedDeviceRecord>,
    grants: BTreeMap<String, PermissionsMask>,
}

#[derive(Clone)]
pub struct ConfigStore {
    inner: Arc<RwLock<StoreInner>>,
}

impl ConfigStore {
    pub fn default_user_dir() -> Result<PathBuf, RemoteError> {
        if let Ok(xdg) = std::env::var("XDG_CONFIG_HOME") {
            let p = PathBuf::from(xdg);
            if p.is_absolute() {
                return Ok(p.join("mutara-remote"));
            }
        }
        let home = std::env::var("HOME")
            .map(PathBuf::from)
            .map_err(|_| RemoteError::Config("HOME environment variable is unset".to_string()))?;
        Ok(home.join(".config/mutara-remote"))
    }

    pub fn open(dir: PathBuf) -> Result<Self, RemoteError> {
        std::fs::create_dir_all(&dir)?;
        if Self::default_user_dir().ok().as_deref() == Some(dir.as_path()) {
            let _ = migrate_legacy_config_from(&dir, &legacy_banyux_candidate_dirs());
        }
        let host_config = load_toml_or_default::<HostConfig>(&dir, "config.toml")?;
        if host_config.schema_version != CONFIG_SCHEMA_VERSION {
            return Err(RemoteError::Config(format!(
                "Unsupported config.toml schema_version {}",
                host_config.schema_version
            )));
        }

        let dev_file: DevicesFile =
            if let Some(df) = load_toml_opt::<DevicesFile>(&dir, "devices.toml")? {
                df
            } else {
                DevicesFile {
                    schema_version: CONFIG_SCHEMA_VERSION,
                    devices: Vec::new(),
                }
            };

        let perm_file: PermissionsFile =
            if let Some(pf) = load_toml_opt::<PermissionsFile>(&dir, "permissions.toml")? {
                pf
            } else {
                PermissionsFile {
                    schema_version: CONFIG_SCHEMA_VERSION,
                    grants: BTreeMap::new(),
                }
            };

        let store = Self {
            inner: Arc::new(RwLock::new(StoreInner {
                dir,
                host_config,
                devices: dev_file.devices,
                grants: perm_file.grants,
            })),
        };
        if let Ok(g) = store.inner.write() {
            Self::flush_inner(&g)?;
        }
        Ok(store)
    }

    pub fn dir(&self) -> PathBuf {
        self.inner
            .read()
            .map(|g| g.dir.clone())
            .unwrap_or_else(|_| PathBuf::from("."))
    }

    pub fn host_config(&self) -> HostConfig {
        self.inner
            .read()
            .map(|g| g.host_config.clone())
            .unwrap_or_default()
    }

    pub fn save_host_config(&self, mut cfg: HostConfig) -> Result<(), RemoteError> {
        cfg.schema_version = CONFIG_SCHEMA_VERSION;
        let mut g = self
            .inner
            .write()
            .map_err(|_| RemoteError::Io("ConfigStore lock poisoned".to_string()))?;
        g.host_config = cfg;
        Self::flush_inner(&g)
    }

    pub fn upsert_paired_device(
        &self,
        mut record: TrustedDeviceRecord,
        permissions: PermissionsMask,
    ) -> Result<(), RemoteError> {
        record.spki_sha256 = record.spki_sha256.to_ascii_lowercase();
        record.revoked = false;
        let mut g = self
            .inner
            .write()
            .map_err(|_| RemoteError::Io("ConfigStore lock poisoned".to_string()))?;
        if let Some(existing) = g
            .devices
            .iter_mut()
            .find(|d| d.device_id == record.device_id || d.spki_sha256 == record.spki_sha256)
        {
            *existing = record.clone();
        } else {
            g.devices.push(record.clone());
        }
        g.grants.insert(record.device_id, permissions);
        Self::flush_inner(&g)
    }

    pub fn revoke_device(&self, device_id: &str) -> Result<Option<String>, RemoteError> {
        let mut g = self
            .inner
            .write()
            .map_err(|_| RemoteError::Io("ConfigStore lock poisoned".to_string()))?;
        let mut revoked_spki = None;
        for dev in &mut g.devices {
            if dev.device_id == device_id {
                dev.revoked = true;
                revoked_spki = Some(dev.spki_sha256.clone());
            }
        }
        g.grants.remove(device_id);
        if revoked_spki.is_some() {
            Self::flush_inner(&g)?;
        }
        Ok(revoked_spki)
    }

    pub fn update_permissions(
        &self,
        device_id: &str,
        permissions: PermissionsMask,
    ) -> Result<(), RemoteError> {
        let mut g = self
            .inner
            .write()
            .map_err(|_| RemoteError::Io("ConfigStore lock poisoned".to_string()))?;
        if !g
            .devices
            .iter()
            .any(|d| d.device_id == device_id && !d.revoked)
        {
            return Err(RemoteError::NotFound(format!(
                "Active paired device '{device_id}' not found"
            )));
        }
        g.grants.insert(device_id.to_string(), permissions);
        Self::flush_inner(&g)
    }

    pub fn lookup_active_by_spki(
        &self,
        spki_hex: &str,
    ) -> Option<(TrustedDeviceRecord, PermissionsMask)> {
        let needle = spki_hex.to_ascii_lowercase();
        let g = self.inner.read().ok()?;
        let dev = g
            .devices
            .iter()
            .find(|d| !d.revoked && d.spki_sha256 == needle)?
            .clone();
        let mask = g.grants.get(&dev.device_id).copied().unwrap_or_default();
        Some((dev, mask))
    }

    pub fn list_devices(&self) -> Vec<(TrustedDeviceRecord, PermissionsMask)> {
        let Ok(g) = self.inner.read() else {
            return Vec::new();
        };
        g.devices
            .iter()
            .map(|d| {
                let m = g.grants.get(&d.device_id).copied().unwrap_or_default();
                (d.clone(), m)
            })
            .collect()
    }

    pub fn active_paired_count(&self) -> usize {
        self.inner
            .read()
            .map(|g| g.devices.iter().filter(|d| !d.revoked).count())
            .unwrap_or(0)
    }

    pub fn sync_trusted_peer_set(&self, set: &TrustedPeerSet) {
        if let Ok(g) = self.inner.read() {
            for d in &g.devices {
                if d.revoked {
                    set.remove_trusted(&d.spki_sha256);
                } else {
                    set.insert_trusted(d.spki_sha256.clone());
                }
            }
        }
    }

    fn flush_inner(g: &StoreInner) -> Result<(), RemoteError> {
        let cfg_s = toml::to_string_pretty(&g.host_config)
            .map_err(|e| RemoteError::Config(format!("Serialize config.toml failed: {e}")))?;
        let dev_s = toml::to_string_pretty(&DevicesFile {
            schema_version: CONFIG_SCHEMA_VERSION,
            devices: g.devices.clone(),
        })
        .map_err(|e| RemoteError::Config(format!("Serialize devices.toml failed: {e}")))?;
        let perm_s = toml::to_string_pretty(&PermissionsFile {
            schema_version: CONFIG_SCHEMA_VERSION,
            grants: g.grants.clone(),
        })
        .map_err(|e| RemoteError::Config(format!("Serialize permissions.toml failed: {e}")))?;
        write_regular_file_atomic(&g.dir, "config.toml", cfg_s.as_bytes(), 0o600, 0o700)?;
        write_regular_file_atomic(&g.dir, "devices.toml", dev_s.as_bytes(), 0o600, 0o700)?;
        write_regular_file_atomic(&g.dir, "permissions.toml", perm_s.as_bytes(), 0o600, 0o700)?;
        Ok(())
    }
}

/// Outbound pinned remote host stored exclusively in `known_hosts.toml` so client pairings
/// never grant inbound authorization on the local `mutara-remote-host` daemon.
#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq)]
pub struct KnownHostRecord {
    pub host_device_id: String,
    pub host_name: String,
    pub spki_sha256: String,
    pub paired_at_unix: u64,
    pub last_endpoint: String,
    pub granted_permissions_bits: u32,
    #[serde(default)]
    pub endpoints: Vec<String>,
}

impl KnownHostRecord {
    pub fn effective_endpoints(&self) -> Vec<String> {
        let mut out = Vec::new();
        for ep in &self.endpoints {
            let trimmed = ep.trim();
            if !trimmed.is_empty() && !out.iter().any(|e| e == trimmed) {
                out.push(trimmed.to_string());
            }
        }
        let last = self.last_endpoint.trim();
        if !last.is_empty() && !out.iter().any(|e| e == last) {
            out.push(last.to_string());
        }
        out
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
struct KnownHostsFile {
    pub schema_version: u32,
    #[serde(default)]
    pub hosts: Vec<KnownHostRecord>,
}

struct KnownHostsInner {
    dir: PathBuf,
    hosts: Vec<KnownHostRecord>,
}

#[derive(Clone)]
pub struct KnownHostsStore {
    inner: Arc<RwLock<KnownHostsInner>>,
}

impl KnownHostsStore {
    pub fn open(dir: PathBuf) -> Result<Self, RemoteError> {
        std::fs::create_dir_all(&dir)?;
        let kh_file =
            load_toml_opt::<KnownHostsFile>(&dir, "known_hosts.toml")?.unwrap_or(KnownHostsFile {
                schema_version: CONFIG_SCHEMA_VERSION,
                hosts: Vec::new(),
            });
        Ok(Self {
            inner: Arc::new(RwLock::new(KnownHostsInner {
                dir,
                hosts: kh_file.hosts,
            })),
        })
    }

    pub fn upsert_known_host(&self, mut record: KnownHostRecord) -> Result<(), RemoteError> {
        record.spki_sha256 = record.spki_sha256.to_ascii_lowercase();
        let mut g = self
            .inner
            .write()
            .map_err(|_| RemoteError::Io("KnownHostsStore lock poisoned".to_string()))?;
        if let Some(existing) = g.hosts.iter_mut().find(|h| {
            h.host_device_id == record.host_device_id || h.spki_sha256 == record.spki_sha256
        }) {
            *existing = record;
        } else {
            g.hosts.push(record);
        }
        Self::flush_inner(&g)
    }

    pub fn remove_known_host(&self, host_device_id: &str) -> Result<bool, RemoteError> {
        let mut g = self
            .inner
            .write()
            .map_err(|_| RemoteError::Io("KnownHostsStore lock poisoned".to_string()))?;
        let before = g.hosts.len();
        g.hosts.retain(|h| h.host_device_id != host_device_id);
        let removed = g.hosts.len() != before;
        if removed {
            Self::flush_inner(&g)?;
        }
        Ok(removed)
    }

    pub fn list_known_hosts(&self) -> Vec<KnownHostRecord> {
        self.inner
            .read()
            .map(|g| g.hosts.clone())
            .unwrap_or_default()
    }

    fn flush_inner(g: &KnownHostsInner) -> Result<(), RemoteError> {
        let raw = toml::to_string_pretty(&KnownHostsFile {
            schema_version: CONFIG_SCHEMA_VERSION,
            hosts: g.hosts.clone(),
        })
        .map_err(|e| RemoteError::Config(format!("Serialize known_hosts.toml failed: {e}")))?;
        write_regular_file_atomic(&g.dir, "known_hosts.toml", raw.as_bytes(), 0o600, 0o700)
    }
}

fn load_toml_opt<T: for<'de> Deserialize<'de>>(
    dir: &Path,
    filename: &str,
) -> Result<Option<T>, RemoteError> {
    let Some((bytes, mode)) = read_regular_file_nofollow(dir, filename, 262_144)? else {
        return Ok(None);
    };
    if mode & 0o002 != 0 {
        return Err(RemoteError::SafetyViolation(format!(
            "Refusing world-writable config file '{filename}'"
        )));
    }
    let text = String::from_utf8(bytes)
        .map_err(|_| RemoteError::Config(format!("'{filename}' is not valid UTF-8")))?;
    let parsed = toml::from_str::<T>(&text)
        .map_err(|e| RemoteError::Config(format!("Invalid TOML in '{filename}': {e}")))?;
    Ok(Some(parsed))
}

fn load_toml_or_default<T: for<'de> Deserialize<'de> + Default>(
    dir: &Path,
    filename: &str,
) -> Result<T, RemoteError> {
    Ok(load_toml_opt(dir, filename)?.unwrap_or_default())
}

pub fn legacy_banyux_candidate_dirs() -> Vec<PathBuf> {
    let mut candidates = Vec::new();
    if let Ok(xdg) = std::env::var("XDG_CONFIG_HOME") {
        let p = PathBuf::from(xdg);
        if p.is_absolute() {
            candidates.push(p.join("banyux-desktop-remote"));
        }
    }
    if let Ok(home_str) = std::env::var("HOME") {
        let home = PathBuf::from(&home_str);
        candidates.push(home.join(".config/banyux-desktop-remote"));
        let rel_home = home.strip_prefix("/").unwrap_or(&home);
        candidates.push(
            PathBuf::from("/mnt/hdd")
                .join(rel_home)
                .join("Backup_SSD_Arch/AKUN_DAN_HOME/.config/banyux-desktop-remote"),
        );
    }
    candidates
}

/// Migrates legacy BANYUX Desktop Remote identity keys, paired devices, and host configuration
/// into `target_dir` if none of the core Mutara Remote state files exist yet.
pub fn migrate_legacy_config_from(
    target_dir: &Path,
    candidate_dirs: &[PathBuf],
) -> Result<bool, RemoteError> {
    let already_initialized = ["config.toml", "devices.toml", "host_identity.key"]
        .iter()
        .any(|name| target_dir.join(name).exists());
    if already_initialized {
        return Ok(false);
    }

    let Some(src_dir) = candidate_dirs.iter().find(|dir| {
        dir.is_dir()
            && (dir.join("host_identity.key").exists()
                || dir.join("devices.toml").exists()
                || dir.join("config.toml").exists())
    }) else {
        return Ok(false);
    };

    std::fs::create_dir_all(target_dir)?;

    for raw_file in [
        "host_identity.key",
        "client_identity.key",
        "devices.toml",
        "permissions.toml",
        "known_hosts.toml",
    ] {
        if let Some((bytes, _mode)) = read_regular_file_nofollow(src_dir, raw_file, 262_144)? {
            write_regular_file_atomic(target_dir, raw_file, &bytes, 0o600, 0o700)?;
        }
    }

    if let Some(mut legacy_cfg) = load_toml_opt::<HostConfig>(src_dir, "config.toml")? {
        if legacy_cfg.device_name.trim().is_empty()
            || legacy_cfg.device_name.trim() == "BANYUX-Host"
        {
            legacy_cfg.device_name = default_hostname();
        }
        let raw = toml::to_string_pretty(&legacy_cfg).map_err(|e| {
            RemoteError::Config(format!("Serialize migrated config.toml failed: {e}"))
        })?;
        write_regular_file_atomic(target_dir, "config.toml", raw.as_bytes(), 0o600, 0o700)?;
    }

    Ok(true)
}

#[cfg(test)]
mod migration_tests {
    use super::*;
    use std::time::{SystemTime, UNIX_EPOCH};

    struct TempDirGuard(PathBuf);

    impl TempDirGuard {
        fn new(prefix: &str) -> Self {
            let nanos = SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .map(|d| d.as_nanos())
                .unwrap_or(0);
            let dir = std::env::temp_dir().join(format!(
                "mutara-remote-test-{prefix}-{}-{nanos}",
                std::process::id()
            ));
            let _ = std::fs::remove_dir_all(&dir);
            std::fs::create_dir_all(&dir).expect("mkdir temp test root");
            Self(dir)
        }

        fn path(&self) -> &Path {
            &self.0
        }
    }

    impl Drop for TempDirGuard {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    #[test]
    fn legacy_banyux_config_migrates_identity_and_paired_devices() {
        let tmp = TempDirGuard::new("migration");
        let legacy_dir = tmp.path().join("legacy-bdr");
        let target_dir = tmp.path().join("mutara-remote");
        std::fs::create_dir_all(&legacy_dir).expect("mkdir legacy");

        std::fs::write(legacy_dir.join("host_identity.key"), "ED25519-TEST-PEM-KEY")
            .expect("write key");
        std::fs::write(
            legacy_dir.join("config.toml"),
            "schema_version = 1\ndevice_name = \"BANYUX-Host\"\nremote_access_enabled = true\nbind_addresses = [\"0.0.0.0:49420\"]\nallow_all_interfaces = true\ndefault_port = 49420\nallow_desktop_when_locked = true\nallowed_share_dirs = []\n",
        )
        .expect("write config");
        std::fs::write(
            legacy_dir.join("devices.toml"),
            "schema_version = 1\n\n[[devices]]\ndevice_id = \"bdr-1635ecdfccc11fed\"\nname = \"INFINIX Infinix X6833B\"\nspki_sha256 = \"1635ecdfccc11fed9ef89102bd3ccf168597290b6628d7a386daf84b1f31e1b1\"\npaired_at_unix = 1700000000\nrevoked = false\nlast_addresses = [\"100.103.237.0\"]\n",
        )
        .expect("write devices");
        std::fs::write(
            legacy_dir.join("permissions.toml"),
            "schema_version = 1\n\n[grants]\nbdr-1635ecdfccc11fed = 63\n",
        )
        .expect("write perms");

        let migrated = migrate_legacy_config_from(&target_dir, std::slice::from_ref(&legacy_dir))
            .expect("migration succeeds");
        assert!(migrated);
        assert_eq!(
            std::fs::read_to_string(target_dir.join("host_identity.key")).expect("read key"),
            "ED25519-TEST-PEM-KEY"
        );

        let store = ConfigStore::open(target_dir.clone()).expect("open migrated store");
        let cfg = store.host_config();
        assert!(cfg.remote_access_enabled);
        assert!(cfg.allow_all_interfaces);
        assert_ne!(cfg.device_name, "BANYUX-Host");
        let devices = store.list_devices();
        assert_eq!(devices.len(), 1);
        assert_eq!(devices[0].0.device_id, "bdr-1635ecdfccc11fed");
        assert_eq!(devices[0].1.bits(), 63);

        let second = migrate_legacy_config_from(&target_dir, &[legacy_dir]).expect("idempotent");
        assert!(!second);
    }
}

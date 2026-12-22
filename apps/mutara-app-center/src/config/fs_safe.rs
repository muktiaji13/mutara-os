// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::AppCenterError;
use std::ffi::CString;
use std::fs::{self, File};
use std::io::{Read, Write};
use std::os::unix::ffi::OsStrExt;
use std::os::unix::fs::PermissionsExt;
use std::os::unix::io::FromRawFd;
use std::path::Path;
use std::sync::atomic::{AtomicU64, Ordering};

static TMP_SEQ: AtomicU64 = AtomicU64::new(1);

struct FdGuard(libc::c_int);

impl Drop for FdGuard {
    fn drop(&mut self) {
        if self.0 >= 0 {
            // SAFETY: closing a valid owned file descriptor.
            unsafe {
                let _ = libc::close(self.0);
            }
        }
    }
}

fn path_to_cstring(p: &Path) -> Result<CString, AppCenterError> {
    CString::new(p.as_os_str().as_bytes())
        .map_err(|_| AppCenterError::UnsafePath("path contains interior NUL byte".to_string()))
}

pub fn check_not_symlink(path: &Path) -> Result<bool, AppCenterError> {
    match fs::symlink_metadata(path) {
        Ok(meta) => {
            if meta.file_type().is_symlink() {
                Err(AppCenterError::UnsafePath(format!(
                    "refusing symlink target '{}'",
                    path.display()
                )))
            } else {
                Ok(true)
            }
        }
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(false),
        Err(e) => Err(AppCenterError::Io(e.to_string())),
    }
}

pub fn read_regular_nofollow(path: &Path, max_bytes: usize) -> Result<Vec<u8>, AppCenterError> {
    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() {
            let _ = check_not_symlink(parent)?;
        }
    }
    let c_path = path_to_cstring(path)?;
    // SAFETY: `c_path` is a valid NUL-terminated string; `O_NOFOLLOW` rejects symlinks atomically.
    let fd = unsafe {
        libc::open(
            c_path.as_ptr(),
            libc::O_RDONLY | libc::O_NOFOLLOW | libc::O_CLOEXEC | libc::O_NONBLOCK,
        )
    };
    if fd < 0 {
        let err = std::io::Error::last_os_error();
        if err.raw_os_error() == Some(libc::ELOOP) {
            return Err(AppCenterError::UnsafePath(format!(
                "symlink rejected on open: '{}'",
                path.display()
            )));
        }
        return Err(AppCenterError::Io(err.to_string()));
    }

    // SAFETY: `fd` is freshly opened and exclusively owned here.
    let file = unsafe { File::from_raw_fd(fd) };
    let meta = file
        .metadata()
        .map_err(|e| AppCenterError::Io(e.to_string()))?;
    if !meta.is_file() {
        return Err(AppCenterError::UnsafePath(format!(
            "'{}' is not a regular file",
            path.display()
        )));
    }
    let len = usize::try_from(meta.len()).unwrap_or(usize::MAX);
    if len > max_bytes {
        return Err(AppCenterError::Io(format!(
            "file '{}' exceeds {} byte cap",
            path.display(),
            max_bytes
        )));
    }

    let mut buf = Vec::with_capacity(len.min(65_536));
    file.take((max_bytes as u64).saturating_add(1))
        .read_to_end(&mut buf)
        .map_err(|e| AppCenterError::Io(e.to_string()))?;
    if buf.len() > max_bytes {
        return Err(AppCenterError::Io(format!(
            "file '{}' exceeded {} byte cap while reading",
            path.display(),
            max_bytes
        )));
    }
    Ok(buf)
}

pub fn write_atomic_nofollow(
    dir: &Path,
    filename: &str,
    data: &[u8],
    mode: u32,
) -> Result<(), AppCenterError> {
    if filename.is_empty() || filename.contains('/') || filename == "." || filename == ".." {
        return Err(AppCenterError::UnsafePath(format!(
            "invalid atomic target filename '{filename}'"
        )));
    }

    if check_not_symlink(dir)? {
        let meta = fs::symlink_metadata(dir).map_err(|e| AppCenterError::Io(e.to_string()))?;
        if !meta.is_dir() {
            return Err(AppCenterError::UnsafePath(format!(
                "'{}' is not a directory",
                dir.display()
            )));
        }
    } else {
        fs::create_dir_all(dir).map_err(|e| AppCenterError::Io(e.to_string()))?;
        let _ = fs::set_permissions(dir, fs::Permissions::from_mode(0o700));
    }

    let target_path = dir.join(filename);
    let _ = check_not_symlink(&target_path)?;

    let c_dir = path_to_cstring(dir)?;
    // SAFETY: `c_dir` is NUL-terminated; `O_DIRECTORY | O_NOFOLLOW` prevents directory symlink traversal.
    let raw_dir_fd = unsafe {
        libc::open(
            c_dir.as_ptr(),
            libc::O_RDONLY | libc::O_DIRECTORY | libc::O_NOFOLLOW | libc::O_CLOEXEC,
        )
    };
    if raw_dir_fd < 0 {
        let err = std::io::Error::last_os_error();
        if err.raw_os_error() == Some(libc::ELOOP) {
            return Err(AppCenterError::UnsafePath(format!(
                "symlink directory rejected: '{}'",
                dir.display()
            )));
        }
        return Err(AppCenterError::Io(err.to_string()));
    }
    let dir_fd = FdGuard(raw_dir_fd);

    let seq = TMP_SEQ.fetch_add(1, Ordering::Relaxed);
    let tmp_name = format!(".{filename}.tmp.{}.{seq}", std::process::id());
    let c_tmp = CString::new(tmp_name.as_bytes())
        .map_err(|_| AppCenterError::UnsafePath("invalid temp name".to_string()))?;
    let c_dst = CString::new(filename.as_bytes())
        .map_err(|_| AppCenterError::UnsafePath("invalid target name".to_string()))?;

    // SAFETY: `openat` creates an exclusive brand-new regular file inside `dir_fd`.
    let raw_tmp_fd = unsafe {
        libc::openat(
            dir_fd.0,
            c_tmp.as_ptr(),
            libc::O_WRONLY | libc::O_CREAT | libc::O_EXCL | libc::O_NOFOLLOW | libc::O_CLOEXEC,
            mode as libc::c_uint,
        )
    };
    if raw_tmp_fd < 0 {
        return Err(AppCenterError::Io(
            std::io::Error::last_os_error().to_string(),
        ));
    }

    // SAFETY: `raw_tmp_fd` is newly created and owned by `tmp_file`.
    let mut tmp_file = unsafe { File::from_raw_fd(raw_tmp_fd) };
    if let Err(e) = tmp_file.write_all(data).and_then(|()| tmp_file.sync_all()) {
        drop(tmp_file);
        unsafe {
            let _ = libc::unlinkat(dir_fd.0, c_tmp.as_ptr(), 0);
        }
        return Err(AppCenterError::Io(e.to_string()));
    }
    drop(tmp_file);

    let mut dst_stat = std::mem::MaybeUninit::<libc::stat>::zeroed();
    // SAFETY: `fstatat` with `AT_SYMLINK_NOFOLLOW` inspects the directory entry without following symlinks.
    let st_rc = unsafe {
        libc::fstatat(
            dir_fd.0,
            c_dst.as_ptr(),
            dst_stat.as_mut_ptr(),
            libc::AT_SYMLINK_NOFOLLOW,
        )
    };
    if st_rc == 0 {
        // SAFETY: `st_rc == 0` guarantees `dst_stat` was initialized.
        let st = unsafe { dst_stat.assume_init() };
        if (st.st_mode & libc::S_IFMT) == libc::S_IFLNK {
            unsafe {
                let _ = libc::unlinkat(dir_fd.0, c_tmp.as_ptr(), 0);
            }
            return Err(AppCenterError::UnsafePath(format!(
                "refusing to overwrite symlink '{}'",
                target_path.display()
            )));
        }
    }

    // SAFETY: both names are valid NUL-terminated relative filenames inside `dir_fd`.
    let ren_rc = unsafe { libc::renameat(dir_fd.0, c_tmp.as_ptr(), dir_fd.0, c_dst.as_ptr()) };
    if ren_rc < 0 {
        let err = std::io::Error::last_os_error();
        unsafe {
            let _ = libc::unlinkat(dir_fd.0, c_tmp.as_ptr(), 0);
        }
        return Err(AppCenterError::Io(err.to_string()));
    }

    // SAFETY: fsync directory fd for crash durability.
    unsafe {
        let _ = libc::fsync(dir_fd.0);
    }
    Ok(())
}

pub fn remove_regular_nofollow(dir: &Path, filename: &str) -> Result<(), AppCenterError> {
    if filename.is_empty() || filename.contains('/') || filename == "." || filename == ".." {
        return Err(AppCenterError::UnsafePath(format!(
            "invalid cache filename '{filename}'"
        )));
    }
    if !check_not_symlink(dir)? {
        return Ok(());
    }
    let c_dir = path_to_cstring(dir)?;
    // SAFETY: `c_dir` is NUL-terminated; `O_DIRECTORY | O_NOFOLLOW` prevents directory symlink traversal.
    let raw_dir_fd = unsafe {
        libc::open(
            c_dir.as_ptr(),
            libc::O_RDONLY | libc::O_DIRECTORY | libc::O_NOFOLLOW | libc::O_CLOEXEC,
        )
    };
    if raw_dir_fd < 0 {
        let err = std::io::Error::last_os_error();
        if err.raw_os_error() == Some(libc::ELOOP) {
            return Err(AppCenterError::UnsafePath(format!(
                "symlink directory rejected: '{}'",
                dir.display()
            )));
        }
        if err.kind() == std::io::ErrorKind::NotFound {
            return Ok(());
        }
        return Err(AppCenterError::Io(err.to_string()));
    }
    let dir_fd = FdGuard(raw_dir_fd);
    let c_name = CString::new(filename.as_bytes())
        .map_err(|_| AppCenterError::UnsafePath("invalid filename NUL".to_string()))?;

    let mut st_buf = std::mem::MaybeUninit::<libc::stat>::zeroed();
    // SAFETY: `fstatat` with `AT_SYMLINK_NOFOLLOW` inspects the entry inside `dir_fd` without following symlinks.
    let st_rc = unsafe {
        libc::fstatat(
            dir_fd.0,
            c_name.as_ptr(),
            st_buf.as_mut_ptr(),
            libc::AT_SYMLINK_NOFOLLOW,
        )
    };
    if st_rc < 0 {
        let err = std::io::Error::last_os_error();
        if err.kind() == std::io::ErrorKind::NotFound {
            return Ok(());
        }
        return Err(AppCenterError::Io(err.to_string()));
    }
    // SAFETY: `st_rc == 0` guarantees `st_buf` is initialized.
    let st = unsafe { st_buf.assume_init() };
    if (st.st_mode & libc::S_IFMT) == libc::S_IFDIR {
        return Err(AppCenterError::UnsafePath(format!(
            "refusing to unlink directory entry '{filename}'"
        )));
    }

    // SAFETY: unlinking non-directory entry inside `dir_fd`.
    let rc = unsafe { libc::unlinkat(dir_fd.0, c_name.as_ptr(), 0) };
    if rc < 0 {
        let err = std::io::Error::last_os_error();
        if err.kind() != std::io::ErrorKind::NotFound {
            return Err(AppCenterError::Io(err.to_string()));
        }
    }
    Ok(())
}

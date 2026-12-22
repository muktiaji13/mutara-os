// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::AppCenterError;
use crate::package::apt::parse_apt_status_fd_line;
use crate::package::model::{
    BackendIndex, BackendKind, BackendMutation, BackendStatus, CancelToken, MutationOutcome,
    PackageDetails, PackageRecord, PackageUpdate, ProgressPhase, ProgressUpdate,
};
use crate::package::pacman::parse_pacman_progress_line_for_op;
use serde::{Deserialize, Serialize};
use std::ffi::OsString;
use std::fs::File;
use std::io::{BufRead, BufReader, Write};
use std::os::unix::io::FromRawFd;
use std::os::unix::process::CommandExt;
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{mpsc, Arc};
use std::thread;
use std::time::Duration;

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(tag = "event", rename_all = "snake_case")]
pub enum HelperJsonEvent {
    Phase {
        phase: ProgressPhase,
        percent: Option<f32>,
        can_cancel: bool,
        detail: String,
    },
    Log {
        line: String,
    },
    Error {
        message: String,
    },
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum HelperStreamKind {
    AptStatusFd3,
    Pacman { is_remove: bool },
}

#[derive(Debug, Clone)]
pub struct CommandOutput {
    pub exit_code: Option<i32>,
    pub stdout: String,
    pub stderr: String,
}

pub trait CommandRunner: Send + Sync {
    fn run_streaming(
        &self,
        program: &str,
        args: &[OsString],
        cancel: &CancelToken,
        on_line: &mut dyn FnMut(&str),
    ) -> Result<CommandOutput, AppCenterError>;
}

#[derive(Debug, Default, Clone)]
pub struct SystemCommandRunner;

impl CommandRunner for SystemCommandRunner {
    fn run_streaming(
        &self,
        program: &str,
        args: &[OsString],
        cancel: &CancelToken,
        on_line: &mut dyn FnMut(&str),
    ) -> Result<CommandOutput, AppCenterError> {
        if cancel.is_cancelled() {
            return Err(AppCenterError::Cancelled);
        }

        let mut child = Command::new(program)
            .args(args)
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .map_err(|e| AppCenterError::Io(format!("Failed to spawn '{program}': {e}")))?;

        let pid = child.id();
        let mut stdin_pipe = child.stdin.take();
        let stdout_pipe = child.stdout.take();
        let stderr_pipe = child.stderr.take();

        let (tx, rx) = mpsc::channel::<(bool, String)>();
        let tx_err = tx.clone();

        let out_handle = stdout_pipe.map(|pipe| {
            thread::spawn(move || {
                let reader = BufReader::new(pipe);
                for line in reader.lines().map_while(Result::ok) {
                    if tx.send((false, line)).is_err() {
                        break;
                    }
                }
            })
        });

        let err_handle = stderr_pipe.map(|pipe| {
            thread::spawn(move || {
                let reader = BufReader::new(pipe);
                for line in reader.lines().map_while(Result::ok) {
                    if tx_err.send((true, line)).is_err() {
                        break;
                    }
                }
            })
        });

        let mut stdout_lines = Vec::new();
        let mut stderr_lines = Vec::new();
        let mut sent_cancel = false;

        loop {
            while let Ok((is_err, line)) = rx.try_recv() {
                on_line(&line);
                if is_err {
                    stderr_lines.push(line);
                } else {
                    stdout_lines.push(line);
                }
            }

            if !sent_cancel && cancel.is_cancelled() && cancel.can_cancel_now() {
                if let Ok(Some(_)) = child.try_wait() {
                    while let Ok((is_err, line)) = rx.try_recv() {
                        on_line(&line);
                        if is_err {
                            stderr_lines.push(line);
                        } else {
                            stdout_lines.push(line);
                        }
                    }
                    break;
                }
                sent_cancel = true;
                if let Some(mut pipe) = stdin_pipe.take() {
                    let _ = pipe.write_all(b"CANCEL\n");
                    let _ = pipe.flush();
                }
                if let Ok(raw_pid) = i32::try_from(pid) {
                    // SAFETY: sending SIGTERM to our direct child PID before DB commit phase.
                    unsafe {
                        let _ = libc::kill(raw_pid, libc::SIGTERM);
                    }
                }
            }

            match rx.recv_timeout(Duration::from_millis(40)) {
                Ok((is_err, line)) => {
                    on_line(&line);
                    if is_err {
                        stderr_lines.push(line);
                    } else {
                        stdout_lines.push(line);
                    }
                }
                Err(mpsc::RecvTimeoutError::Timeout) => {
                    if let Ok(Some(_)) = child.try_wait() {
                        while let Ok((is_err, line)) = rx.try_recv() {
                            on_line(&line);
                            if is_err {
                                stderr_lines.push(line);
                            } else {
                                stdout_lines.push(line);
                            }
                        }
                        break;
                    }
                }
                Err(mpsc::RecvTimeoutError::Disconnected) => break,
            }
        }

        drop(stdin_pipe);
        if let Some(h) = out_handle {
            let _ = h.join();
        }
        if let Some(h) = err_handle {
            let _ = h.join();
        }

        let status = child
            .wait()
            .map_err(|e| AppCenterError::Io(format!("Failed waiting on '{program}': {e}")))?;

        if (sent_cancel || cancel.is_cancelled()) && !status.success() {
            return Err(AppCenterError::Cancelled);
        }

        Ok(CommandOutput {
            exit_code: status.code(),
            stdout: stdout_lines.join("\n"),
            stderr: stderr_lines.join("\n"),
        })
    }
}

pub fn run_helper_managed_subprocess<R>(
    program: &str,
    args: &[String],
    mode: HelperStreamKind,
    cancel_reader: Option<R>,
    emit: &mut dyn FnMut(HelperJsonEvent),
) -> Result<i32, String>
where
    R: BufRead + Send + 'static,
{
    let mut status_pipe: Option<(libc::c_int, libc::c_int)> = None;
    if mode == HelperStreamKind::AptStatusFd3 {
        let mut fds = [-1 as libc::c_int; 2];
        // SAFETY: `fds` points to a valid 2-element `c_int` array.
        let rc = unsafe { libc::pipe(fds.as_mut_ptr()) };
        if rc < 0 {
            return Err(format!(
                "Failed creating APT::Status-Fd pipe: {}",
                std::io::Error::last_os_error()
            ));
        }
        // SAFETY: `fds[0]` is a valid open pipe fd.
        unsafe {
            let _ = libc::fcntl(fds[0], libc::F_SETFD, libc::FD_CLOEXEC);
        }
        status_pipe = Some((fds[0], fds[1]));
    }

    let mut cmd = Command::new(program);
    cmd.args(args)
        .stdin(Stdio::null())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());

    if let Some((_, write_fd)) = status_pipe {
        // SAFETY: `dup2`, `close`, and `fcntl` are async-signal-safe POSIX syscalls.
        unsafe {
            cmd.pre_exec(move || {
                if write_fd != 3 {
                    if libc::dup2(write_fd, 3) < 0 {
                        return Err(std::io::Error::last_os_error());
                    }
                    let _ = libc::close(write_fd);
                } else {
                    let flags = libc::fcntl(3, libc::F_GETFD);
                    if flags >= 0 {
                        let _ = libc::fcntl(3, libc::F_SETFD, flags & !libc::FD_CLOEXEC);
                    }
                }
                Ok(())
            });
        }
    }

    let mut child = match cmd.spawn() {
        Ok(c) => c,
        Err(e) => {
            if let Some((r_fd, w_fd)) = status_pipe {
                // SAFETY: closing owned pipe fds on spawn failure.
                unsafe {
                    let _ = libc::close(r_fd);
                    let _ = libc::close(w_fd);
                }
            }
            return Err(format!("Failed to spawn {program}: {e}"));
        }
    };

    let child_pid = child.id();
    let in_commit = Arc::new(AtomicBool::new(false));
    let was_cancelled = Arc::new(AtomicBool::new(false));

    let (tx, rx) = mpsc::channel::<(bool, String)>();
    let tx_err = tx.clone();

    let status_h = if let Some((r_fd, w_fd)) = status_pipe {
        // SAFETY: `w_fd` is owned by the parent and already duplicated in child; `r_fd` transfers to `File`.
        let status_file = unsafe {
            let _ = libc::close(w_fd);
            File::from_raw_fd(r_fd)
        };
        let tx_status = tx.clone();
        Some(thread::spawn(move || {
            for l in BufReader::new(status_file).lines().map_while(Result::ok) {
                if tx_status.send((true, l)).is_err() {
                    break;
                }
            }
        }))
    } else {
        None
    };

    let out_h = child.stdout.take().map(|p| {
        let tx_out = tx.clone();
        thread::spawn(move || {
            for l in BufReader::new(p).lines().map_while(Result::ok) {
                if tx_out.send((false, l)).is_err() {
                    break;
                }
            }
        })
    });
    drop(tx);

    let err_h = child.stderr.take().map(|p| {
        thread::spawn(move || {
            for l in BufReader::new(p).lines().map_while(Result::ok) {
                if tx_err.send((false, l)).is_err() {
                    break;
                }
            }
        })
    });

    if let Some(cr) = cancel_reader {
        let commit_flag = in_commit.clone();
        let cancelled_flag = was_cancelled.clone();
        thread::spawn(move || {
            for l in cr.lines().map_while(Result::ok) {
                if l.trim() == "CANCEL" {
                    if !commit_flag.load(Ordering::SeqCst) {
                        cancelled_flag.store(true, Ordering::SeqCst);
                        if let Ok(raw_pid) = i32::try_from(child_pid) {
                            // SAFETY: helper signals its own direct child (`apt-get` or `pacman`) while pre-commit.
                            unsafe {
                                let _ = libc::kill(raw_pid, libc::SIGTERM);
                            }
                        }
                    }
                    break;
                }
            }
        });
    }

    while let Ok((from_status_fd, line)) = rx.recv() {
        let parsed = match mode {
            HelperStreamKind::AptStatusFd3 => {
                if from_status_fd {
                    parse_apt_status_fd_line(&line)
                } else {
                    None
                }
            }
            HelperStreamKind::Pacman { is_remove } => {
                parse_pacman_progress_line_for_op(&line, is_remove)
            }
        };
        if let Some(u) = parsed {
            if !u.can_cancel {
                in_commit.store(true, Ordering::SeqCst);
            }
            emit(HelperJsonEvent::Phase {
                phase: u.phase,
                percent: u.percent,
                can_cancel: u.can_cancel,
                detail: u.message,
            });
        } else {
            emit(HelperJsonEvent::Log { line });
        }
    }

    if let Some(h) = status_h {
        let _ = h.join();
    }
    if let Some(h) = out_h {
        let _ = h.join();
    }
    if let Some(h) = err_h {
        let _ = h.join();
    }

    let st = child
        .wait()
        .map_err(|e| format!("Failed waiting on {program}: {e}"))?;
    if st.success() {
        Ok(0)
    } else if was_cancelled.load(Ordering::SeqCst) {
        Ok(130)
    } else {
        Ok(st.code().unwrap_or(1))
    }
}

pub fn classify_helper_exit(
    backend_label: &str,
    out: CommandOutput,
    collected_logs: Vec<String>,
) -> Result<MutationOutcome, AppCenterError> {
    match out.exit_code {
        Some(0) => Ok(MutationOutcome {
            summary: format!("{backend_label} transaction completed successfully."),
            log_lines: collected_logs,
        }),
        Some(126) | Some(127) => Err(AppCenterError::AuthorizationFailed(
            "PolicyKit authentication was dismissed or denied.".to_string(),
        )),
        code => {
            let mut clean_lines: Vec<String> = Vec::new();
            for line in out.stderr.lines() {
                let t = line.trim();
                if !t.is_empty() && serde_json::from_str::<HelperJsonEvent>(t).is_err() {
                    clean_lines.push(t.to_string());
                }
            }
            for line in &collected_logs {
                let t = line.trim();
                if !t.is_empty()
                    && serde_json::from_str::<HelperJsonEvent>(t).is_err()
                    && !clean_lines.iter().any(|x| x == t)
                {
                    clean_lines.push(t.to_string());
                }
            }
            if clean_lines.is_empty() {
                for line in out.stdout.lines() {
                    let t = line.trim();
                    if t.is_empty() {
                        continue;
                    }
                    if let Ok(evt) = serde_json::from_str::<HelperJsonEvent>(t) {
                        match evt {
                            HelperJsonEvent::Error { message } => clean_lines.push(message),
                            HelperJsonEvent::Log { line: l } => clean_lines.push(l),
                            HelperJsonEvent::Phase { detail, .. } => clean_lines.push(detail),
                        }
                    } else {
                        clean_lines.push(t.to_string());
                    }
                }
            }

            let combined = clean_lines.join("\n");
            let lower = combined.to_ascii_lowercase();
            if lower.contains("temporary failure resolving")
                || lower.contains("failed to fetch")
                || lower.contains("unable to fetch")
                || lower.contains("failed retrieving file")
                || lower.contains("could not resolve host")
                || lower.contains("returned error: 404")
            {
                return Err(AppCenterError::NetworkError(combined.trim().to_string()));
            }
            Err(AppCenterError::TransactionFailed {
                backend: backend_label.to_string(),
                exit_code: code,
                stderr: combined.trim().to_string(),
            })
        }
    }
}

pub trait PackageBackend: Send + Sync {
    fn kind(&self) -> BackendKind;
    fn is_available(&self) -> bool;
    fn status_summary(&self) -> BackendStatus;
    fn load_index(&self) -> Result<BackendIndex, AppCenterError>;
    fn list_installed(&self) -> Result<Vec<PackageRecord>, AppCenterError>;
    fn list_updates(&self) -> Result<Vec<PackageUpdate>, AppCenterError>;
    fn get_details(&self, package_id: &str) -> Result<Option<PackageDetails>, AppCenterError>;
    fn execute_mutation(
        &self,
        op: BackendMutation,
        cancel: &CancelToken,
        progress: &mut dyn FnMut(ProgressUpdate),
    ) -> Result<MutationOutcome, AppCenterError>;
}

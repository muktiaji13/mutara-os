use std::fs::{self, File};
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};
use std::process::Command;

const MAX_LOG_TAIL_BYTES: u64 = 64 * 1024;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LogTab {
    Activity,
    Panel,
    Queue,
    Wings,
}

pub fn tail_file_lines(path: &Path, max_lines: usize) -> String {
    let Ok(mut file) = File::open(path) else {
        return format!("No log file found or accessible yet at {}", path.display());
    };
    let Ok(meta) = file.metadata() else {
        return format!("No log file found or accessible yet at {}", path.display());
    };
    let file_len = meta.len();
    if file_len == 0 {
        return format!("(Log file is currently empty: {})", path.display());
    }

    let start_offset = file_len.saturating_sub(MAX_LOG_TAIL_BYTES);
    if file.seek(SeekFrom::Start(start_offset)).is_err() {
        return format!("No log file found or accessible yet at {}", path.display());
    }

    let cap = (file_len - start_offset) as usize;
    let mut buf = Vec::with_capacity(cap);
    if file.take(MAX_LOG_TAIL_BYTES).read_to_end(&mut buf).is_err() {
        return format!("No log file found or accessible yet at {}", path.display());
    }

    let slice = if start_offset > 0 {
        match buf.iter().position(|&b| b == b'\n') {
            Some(nl_idx) if nl_idx + 1 < buf.len() => &buf[nl_idx + 1..],
            _ => buf.as_slice(),
        }
    } else {
        buf.as_slice()
    };

    let content = String::from_utf8_lossy(slice);
    let all: Vec<&str> = content.lines().collect();
    if all.is_empty() {
        return format!("(Log file is currently empty: {})", path.display());
    }
    let start = all.len().saturating_sub(max_lines);
    all[start..].join("\n")
}

fn newest_laravel_log(dir: &Path) -> Option<PathBuf> {
    let entries = fs::read_dir(dir).ok()?;
    let mut candidates: Vec<PathBuf> = entries
        .filter_map(|e| e.ok().map(|x| x.path()))
        .filter(|p| {
            p.file_name()
                .and_then(|n| n.to_str())
                .map(|s| s.starts_with("laravel-") && s.ends_with(".log"))
                .unwrap_or(false)
        })
        .collect();
    candidates.sort();
    candidates.pop()
}

fn run_journalctl(unit: &str, lines: usize) -> String {
    match Command::new("journalctl")
        .args(["--no-pager", "-n", &lines.to_string(), "-u", unit])
        .output()
    {
        Ok(out) => {
            let txt = String::from_utf8_lossy(&out.stdout).trim().to_string();
            if txt.is_empty() {
                format!("(No journal entries recorded yet for {})", unit)
            } else {
                txt
            }
        }
        Err(err) => format!("Unable to read journalctl for {}: {}", unit, err),
    }
}

pub fn read_diagnostic_log(tab: LogTab) -> String {
    match tab {
        LogTab::Activity => String::new(),
        LogTab::Panel => {
            let log_dir = Path::new("/var/www/pterodactyl/storage/logs");
            let mut sections = Vec::new();
            if let Some(laravel_path) = newest_laravel_log(log_dir) {
                sections.push(format!(
                    "=== {} ===\n{}",
                    laravel_path.display(),
                    tail_file_lines(&laravel_path, 60)
                ));
            } else {
                sections.push(
                    "=== Laravel Application Log ===\n(No laravel-*.log generated yet - Panel is clean.)"
                        .to_string(),
                );
            }
            let nginx_err = Path::new("/var/log/nginx/pterodactyl.app-error.log");
            if nginx_err.is_file() {
                sections.push(format!(
                    "=== /var/log/nginx/pterodactyl.app-error.log ===\n{}",
                    tail_file_lines(nginx_err, 20)
                ));
            }
            sections.join("\n\n")
        }
        LogTab::Queue => run_journalctl("pteroq.service", 80),
        LogTab::Wings => run_journalctl("wings.service", 80),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    use std::time::{SystemTime, UNIX_EPOCH};

    #[test]
    fn tail_file_lines_returns_last_n_lines_and_handles_missing_file() {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let file = std::env::temp_dir().join(format!("mutara_log_test_{}.log", nanos));
        let missing = std::env::temp_dir().join(format!("mutara_log_missing_{}.log", nanos));

        assert!(tail_file_lines(&missing, 5).contains("No log file found"));

        fs::write(&file, "l1\nl2\nl3\nl4\nl5\nl6\n").unwrap();
        let tailed = tail_file_lines(&file, 3);
        assert_eq!(tailed, "l4\nl5\nl6");

        let _ = fs::remove_file(&file);
    }

    #[test]
    fn tail_file_lines_reads_bounded_end_window_without_reading_full_file() {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let file = std::env::temp_dir().join(format!("mutara_log_large_{}.log", nanos));

        // Put non-UTF8 bytes at the head of a >128 KiB file: a full-file read_to_string
        // fails at byte 0, whereas a bounded SeekFrom::End reader reads only the tail window.
        let mut raw = vec![0xFFu8, 0xFEu8, b'\n'];
        for i in 0..4000 {
            raw.extend_from_slice(
                format!("historical-log-line-{i:05}-padding-0123456789\n").as_bytes(),
            );
        }
        raw.extend_from_slice(b"tail-alpha\ntail-beta\ntail-gamma\n");
        fs::write(&file, &raw).unwrap();

        let tailed = tail_file_lines(&file, 3);
        let _ = fs::remove_file(&file);
        assert_eq!(tailed, "tail-alpha\ntail-beta\ntail-gamma");
    }
}

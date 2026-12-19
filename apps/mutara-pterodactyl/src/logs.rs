use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum LogTab {
    Activity,
    Panel,
    Queue,
    Wings,
}

pub fn tail_file_lines(path: &Path, max_lines: usize) -> String {
    match fs::read_to_string(path) {
        Ok(content) => {
            let all: Vec<&str> = content.lines().collect();
            if all.is_empty() {
                return format!("(Log file is currently empty: {})", path.display());
            }
            let start = all.len().saturating_sub(max_lines);
            all[start..].join("\n")
        }
        Err(_) => format!("No log file found or accessible yet at {}", path.display()),
    }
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
                    "=== Laravel Application Log ===\n(No laravel-*.log generated yet — Panel is clean.)"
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
        let nanos = SystemTime::now().duration_since(UNIX_EPOCH).unwrap().as_nanos();
        let file = std::env::temp_dir().join(format!("mutara_log_test_{}.log", nanos));
        let missing = std::env::temp_dir().join(format!("mutara_log_missing_{}.log", nanos));

        assert!(tail_file_lines(&missing, 5).contains("No log file found"));

        fs::write(&file, "l1\nl2\nl3\nl4\nl5\nl6\n").unwrap();
        let tailed = tail_file_lines(&file, 3);
        assert_eq!(tailed, "l4\nl5\nl6");

        let _ = fs::remove_file(&file);
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use gtk4::gio::ApplicationFlags;
use gtk4::glib;
use gtk4::gsk::prelude::GskRendererExt;
use gtk4::prelude::*;
use mutara_remote_client::ui::{load_mutara_remote_css, RemoteAppWindow};
use remote_core::fs_safe::ensure_current_process_not_root;
use std::path::PathBuf;
use std::process::ExitCode;
use std::time::Duration;

const APP_ID: &str = "org.mutara.Remote";

#[derive(Clone, Debug)]
struct LaunchOptions {
    initial_tab: Option<String>,
    window_size: Option<(i32, i32)>,
    maximize: bool,
    screenshot_out: Option<PathBuf>,
    quit_after_ms: Option<u64>,
}

impl Default for LaunchOptions {
    fn default() -> Self {
        Self {
            initial_tab: None,
            window_size: None,
            maximize: true,
            screenshot_out: None,
            quit_after_ms: None,
        }
    }
}

fn is_valid_tab(tab: &str) -> bool {
    matches!(tab, "host" | "devices" | "shell" | "desktop" | "transfer")
}

fn parse_launch_options<I, S>(args: I) -> Result<Option<LaunchOptions>, String>
where
    I: IntoIterator<Item = S>,
    S: AsRef<str>,
{
    let mut opts = LaunchOptions::default();
    let mut iter = args.into_iter();
    while let Some(arg) = iter.next() {
        match arg.as_ref() {
            "-h" | "--help" => {
                println!(
                    "Mutara Remote GUI (mutara-remote-gtk v{})\n\
                     Usage: mutara-remote-gtk [OPTIONS]\n  \
                       --tab <host|devices|shell|desktop|transfer>  Open initial tab\n  \
                       --window-size <WxH>                          Window size (e.g. 980x640)\n  \
                       --no-maximize                                Open unmaximized\n  \
                       --screenshot-out <path>                      Capture Cairo PNG snapshot and exit\n  \
                       --quit-after-ms <ms>                         Auto-close window after delay\n  \
                       -V, --version                                Print version\n  \
                       -h, --help                                   Print help",
                    env!("CARGO_PKG_VERSION")
                );
                return Ok(None);
            }
            "-V" | "--version" => {
                println!("mutara-remote-gtk {}", env!("CARGO_PKG_VERSION"));
                return Ok(None);
            }
            "--no-maximize" => opts.maximize = false,
            "--tab" => {
                let raw = iter
                    .next()
                    .ok_or_else(|| "Missing tab slug after --tab".to_string())?;
                let tab = raw.as_ref().trim();
                if !is_valid_tab(tab) {
                    return Err(format!(
                        "Unknown --tab '{tab}' (expected host|devices|shell|desktop|transfer)"
                    ));
                }
                opts.initial_tab = Some(tab.to_string());
            }
            "--window-size" => {
                let raw_item = iter
                    .next()
                    .ok_or_else(|| "Missing WxH after --window-size".to_string())?;
                let raw = raw_item.as_ref().trim();
                let Some((w_s, h_s)) = raw.split_once('x').or_else(|| raw.split_once('X')) else {
                    return Err(format!("Invalid --window-size '{raw}' (expected WxH)"));
                };
                let w = w_s
                    .parse::<i32>()
                    .map_err(|_| format!("Invalid width in --window-size '{raw}'"))?;
                let h = h_s
                    .parse::<i32>()
                    .map_err(|_| format!("Invalid height in --window-size '{raw}'"))?;
                if w < 640 || h < 420 {
                    return Err(format!("--window-size '{raw}' too small (min 640x420)"));
                }
                opts.window_size = Some((w, h));
                opts.maximize = false;
            }
            "--screenshot-out" => {
                let path_item = iter
                    .next()
                    .ok_or_else(|| "Missing path after --screenshot-out".to_string())?;
                opts.screenshot_out = Some(PathBuf::from(path_item.as_ref()));
            }
            "--quit-after-ms" => {
                let ms_item = iter
                    .next()
                    .ok_or_else(|| "Missing milliseconds after --quit-after-ms".to_string())?;
                let ms = ms_item
                    .as_ref()
                    .trim()
                    .parse::<u64>()
                    .map_err(|_| "Invalid integer after --quit-after-ms".to_string())?;
                opts.quit_after_ms = Some(ms);
            }
            unknown => return Err(format!("Unknown argument '{unknown}'")),
        }
    }
    Ok(Some(opts))
}

fn main() -> ExitCode {
    if let Err(err) = ensure_current_process_not_root() {
        eprintln!("mutara-remote-gtk security error: {err}");
        return ExitCode::from(2);
    }

    let opts = match parse_launch_options(std::env::args().skip(1)) {
        Ok(Some(o)) => o,
        Ok(None) => return ExitCode::SUCCESS,
        Err(err) => {
            eprintln!("mutara-remote-gtk error: {err}");
            return ExitCode::from(2);
        }
    };

    if std::env::var_os("GSK_RENDERER").is_none() {
        std::env::set_var("GSK_RENDERER", "cairo");
    }

    let non_unique = opts.screenshot_out.is_some()
        || opts.quit_after_ms.is_some()
        || std::env::var("MUTARA_NON_UNIQUE").ok().as_deref() == Some("1");
    let flags = if non_unique {
        ApplicationFlags::NON_UNIQUE
    } else {
        ApplicationFlags::empty()
    };

    let app = gtk4::Application::builder()
        .application_id(APP_ID)
        .flags(flags)
        .build();

    app.connect_startup(|_| {
        load_mutara_remote_css();
    });

    let opts_activate = opts.clone();
    app.connect_activate(move |app| {
        if let Some(existing) = app.active_window() {
            existing.present();
            return;
        }

        let win = RemoteAppWindow::new_for_app(app);
        let gtk_win = win.gtk_window();

        if let Some(tab) = opts_activate.initial_tab.as_deref() {
            win.switch_tab(tab);
            if tab == "shell" && opts_activate.screenshot_out.is_some() {
                win.feed_shell_output(
                    b"\x1b[1;36mMutara Remote PTY Shell\x1b[0m (Pure-Rust VtScreen)\r\n\
                      \x1b[32muser@mutara-host\x1b[0m:~$ ",
                );
            }
        }

        if let Some((w, h)) = opts_activate.window_size {
            gtk_win.set_default_size(w, h);
        } else if opts_activate.maximize {
            gtk_win.maximize();
        }
        win.present();

        if let Some(shot_path) = opts_activate.screenshot_out.clone() {
            let win_shot = win.clone();
            let auto_close = opts_activate.quit_after_ms.is_none();
            let delay_ms = opts_activate
                .quit_after_ms
                .map(|ms| ms.saturating_sub(250).max(300))
                .unwrap_or(950);
            glib::timeout_add_local(Duration::from_millis(delay_ms), move || {
                if let Some(parent) = shot_path.parent() {
                    if !parent.as_os_str().is_empty() {
                        let _ = std::fs::create_dir_all(parent);
                    }
                }
                let gwin = win_shot.gtk_window();
                let paintable = gtk4::WidgetPaintable::new(Some(gwin));
                let w = gwin.width().max(1) as f64;
                let h = gwin.height().max(1) as f64;
                let snap = gtk4::Snapshot::new();
                gtk4::gdk::prelude::PaintableExt::snapshot(&paintable, &snap, w, h);
                if let Some(node) = snap.to_node() {
                    let renderer = gtk4::gsk::CairoRenderer::new();
                    if renderer.realize(gwin.surface().as_ref()).is_ok() {
                        let tex = renderer.render_texture(&node, None);
                        let _ = gtk4::gdk::prelude::TextureExt::save_to_png(&tex, &shot_path);
                        renderer.unrealize();
                    }
                }
                if auto_close {
                    win_shot.close();
                }
                glib::ControlFlow::Break
            });
        }

        if let Some(ms) = opts_activate.quit_after_ms {
            let win_quit = win.clone();
            glib::timeout_add_local(Duration::from_millis(ms), move || {
                win_quit.close();
                glib::ControlFlow::Break
            });
        }
    });

    let prog = std::env::args()
        .next()
        .unwrap_or_else(|| "mutara-remote-gtk".to_string());
    let code = app.run_with_args(&[prog]);
    ExitCode::from(code.value() as u8)
}

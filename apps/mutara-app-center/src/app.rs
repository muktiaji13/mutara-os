// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::cache::VersionedCacheStore;
use crate::config::settings::SettingsStore;
use crate::package::apt::{AptBackend, MUTARA_APT_SOURCE_NAME};
use crate::package::backend::PackageBackend;
use crate::package::flatpak::FlatpakBackend;
use crate::package::model::BackendKind;
use crate::package::mutara::MutaraReleaseBackend;
use crate::package::pacman::PacmanBackend;
use crate::ui::{current_idle_timer_count, AppCenterShell, RcShell};
use gtk4::gsk::prelude::GskRendererExt;
use gtk4::prelude::*;
use serde::Serialize;
use std::cell::RefCell;
use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::sync::Arc;
use std::time::Duration;

pub const APP_ID: &str = "org.mutara.AppCenter";
pub const APP_NAME: &str = "Mutara App Center";
pub const APP_VERSION: &str = env!("CARGO_PKG_VERSION");

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum AppPage {
    Home,
    Search,
    Categories,
    AppDetails,
    Installed,
    Updates,
    Queue,
    Settings,
}

impl AppPage {
    pub fn stack_name(self) -> &'static str {
        match self {
            Self::Home => "discover",
            Self::Search => "search",
            Self::Categories => "categories",
            Self::AppDetails => "details",
            Self::Installed => "installed",
            Self::Updates => "updates",
            Self::Queue => "queue",
            Self::Settings => "settings",
        }
    }

    pub fn display_title(self) -> &'static str {
        match self {
            Self::Home => "Discover",
            Self::Search => "Search Packages",
            Self::Categories => "Categories",
            Self::AppDetails => "Application Details",
            Self::Installed => "Installed Applications",
            Self::Updates => "Updates",
            Self::Queue => "Operation Queue",
            Self::Settings => "Settings",
        }
    }

    pub fn parse_slug(raw: &str) -> Option<Self> {
        match raw.trim().to_ascii_lowercase().as_str() {
            "home" | "discover" => Some(Self::Home),
            "search" => Some(Self::Search),
            "categories" => Some(Self::Categories),
            "details" | "app-details" => Some(Self::AppDetails),
            "installed" => Some(Self::Installed),
            "updates" => Some(Self::Updates),
            "queue" => Some(Self::Queue),
            "settings" => Some(Self::Settings),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct GuiLaunchOptions {
    pub page: Option<AppPage>,
    pub app_id: Option<String>,
    pub deb_file: Option<PathBuf>,
    pub window_size: Option<(i32, i32)>,
    pub screenshot_out: Option<PathBuf>,
    pub quit_after_ms: Option<u64>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum CliAction {
    PrintVersion,
    PrintHelp,
    Doctor,
    StatusJson,
    LaunchGui(GuiLaunchOptions),
}

pub fn parse_window_size_str(raw: &str) -> Result<(i32, i32), String> {
    let trimmed = raw.trim();
    let Some((w_s, h_s)) = trimmed.split_once('x').or_else(|| trimmed.split_once('X')) else {
        return Err(format!(
            "Invalid --window-size '{trimmed}' (expected WxH, e.g. 1024x680)"
        ));
    };
    let w = w_s
        .parse::<i32>()
        .map_err(|_| format!("Invalid width in --window-size '{trimmed}'"))?;
    let h = h_s
        .parse::<i32>()
        .map_err(|_| format!("Invalid height in --window-size '{trimmed}'"))?;
    if w < 620 || h < 420 {
        return Err(format!(
            "--window-size '{trimmed}' is below minimum supported 620x420"
        ));
    }
    Ok((w, h))
}

pub fn parse_cli_args(args: &[String]) -> Result<CliAction, String> {
    if args.is_empty() {
        return Ok(CliAction::LaunchGui(GuiLaunchOptions::default()));
    }
    if args.len() == 1 {
        match args[0].as_str() {
            "-V" | "--version" => return Ok(CliAction::PrintVersion),
            "-h" | "--help" => return Ok(CliAction::PrintHelp),
            "--doctor" => return Ok(CliAction::Doctor),
            "--status-json" => return Ok(CliAction::StatusJson),
            _ => {}
        }
    }

    let mut opts = GuiLaunchOptions::default();
    let mut i = 0usize;
    while i < args.len() {
        let arg = args[i].as_str();
        match arg {
            "--open-page" | "--page" => {
                let raw = args
                    .get(i + 1)
                    .ok_or_else(|| format!("Missing page slug after {arg}"))?;
                let page = AppPage::parse_slug(raw).ok_or_else(|| {
                    format!("Unknown page '{raw}' (expected discover|search|categories|installed|updates|queue|settings|details)")
                })?;
                opts.page = Some(page);
                i += 2;
            }
            "--app-id" => {
                let raw = args
                    .get(i + 1)
                    .ok_or_else(|| "Missing application ID after --app-id".to_string())?;
                opts.app_id = Some(raw.trim().to_string());
                i += 2;
            }
            "--install-deb" => {
                let raw = args
                    .get(i + 1)
                    .ok_or_else(|| "Missing .deb path after --install-deb".to_string())?;
                opts.deb_file = Some(PathBuf::from(raw));
                i += 2;
            }
            "--window-size" => {
                let raw = args
                    .get(i + 1)
                    .ok_or_else(|| "Missing WxH after --window-size".to_string())?;
                opts.window_size = Some(parse_window_size_str(raw)?);
                i += 2;
            }
            "--screenshot-out" => {
                let raw = args
                    .get(i + 1)
                    .ok_or_else(|| "Missing output PNG path after --screenshot-out".to_string())?;
                opts.screenshot_out = Some(PathBuf::from(raw));
                i += 2;
            }
            "--quit-after-ms" => {
                let raw = args
                    .get(i + 1)
                    .ok_or_else(|| "Missing milliseconds after --quit-after-ms".to_string())?;
                let ms = raw
                    .trim()
                    .parse::<u64>()
                    .map_err(|_| format!("Invalid integer '{raw}' after --quit-after-ms"))?;
                opts.quit_after_ms = Some(ms);
                i += 2;
            }
            other
                if !other.starts_with('-')
                    && other.ends_with(".deb")
                    && opts.deb_file.is_none() =>
            {
                opts.deb_file = Some(PathBuf::from(other));
                i += 1;
            }
            other => {
                return Err(format!(
                    "Unrecognized option '{other}'. Run with --help for usage."
                ));
            }
        }
    }
    Ok(CliAction::LaunchGui(opts))
}

pub fn default_host_backends(cache_dir: &Path) -> Vec<Arc<dyn PackageBackend>> {
    vec![
        Arc::new(MutaraReleaseBackend::new_host(cache_dir.to_path_buf())),
        Arc::new(AptBackend::new_host(cache_dir.to_path_buf())),
        Arc::new(PacmanBackend::new_host(cache_dir.to_path_buf())),
        Arc::new(FlatpakBackend::new_host(cache_dir.to_path_buf())),
    ]
}

#[derive(Serialize)]
struct ControlCenterStatusPayload {
    app_id: &'static str,
    app_name: &'static str,
    version: &'static str,
    installed: bool,
    mutara_apt_configured: bool,
    flathub_configured: bool,
    default_source_policy: String,
    update_check_policy: &'static str,
    backends: Vec<crate::package::model::BackendStatus>,
}

pub fn render_status_json(
    backends: &[Arc<dyn PackageBackend>],
    settings_store: &SettingsStore,
) -> String {
    let statuses: Vec<_> = backends.iter().map(|b| b.status_summary()).collect();
    let mutara_apt_configured = statuses.iter().any(|s| {
        s.backend == BackendKind::Apt
            && s.available
            && s.configured_sources
                .iter()
                .any(|r| r == MUTARA_APT_SOURCE_NAME)
    });
    let flathub_configured = statuses.iter().any(|s| {
        s.backend == BackendKind::Flatpak
            && s.available
            && s.configured_sources.iter().any(|r| r == "flathub")
    });
    let cfg = settings_store
        .load()
        .map(|r| r.settings)
        .unwrap_or_default();
    let payload = ControlCenterStatusPayload {
        app_id: APP_ID,
        app_name: APP_NAME,
        version: APP_VERSION,
        installed: true,
        mutara_apt_configured,
        flathub_configured,
        default_source_policy: format!("{:?}", cfg.source_preference),
        update_check_policy: "manual",
        backends: statuses,
    };
    serde_json::to_string_pretty(&payload).unwrap_or_else(|_| "{}".to_string())
}

pub fn render_doctor_report(
    backends: &[Arc<dyn PackageBackend>],
    settings_store: &SettingsStore,
    cache_dir: &Path,
) -> String {
    let mut lines = vec![
        format!("{APP_NAME} ({APP_ID}) v{APP_VERSION}"),
        format!("Config Dir : {}", settings_store.config_dir().display()),
        format!("Cache Dir  : {}", cache_dir.display()),
    ];
    for b in backends {
        let st = b.status_summary();
        lines.push(format!(
            "Backend {:<8}: available={} sources={:?}",
            st.backend.display_label(),
            st.available,
            st.configured_sources
        ));
    }
    lines.join("\n")
}

pub fn active_idle_timer_count() -> usize {
    current_idle_timer_count()
}

pub fn run_gui(opts: GuiLaunchOptions) -> i32 {
    if std::env::var_os("GSK_RENDERER").is_none() {
        std::env::set_var("GSK_RENDERER", "cairo");
    }
    if gtk4::init().is_err() {
        eprintln!("Error: Failed to initialize GTK4 display.");
        return 1;
    }

    let non_unique = opts.screenshot_out.is_some()
        || opts.quit_after_ms.is_some()
        || std::env::var("MUTARA_NON_UNIQUE").ok().as_deref() == Some("1");
    let flags = if non_unique {
        gtk4::gio::ApplicationFlags::HANDLES_COMMAND_LINE | gtk4::gio::ApplicationFlags::NON_UNIQUE
    } else {
        gtk4::gio::ApplicationFlags::HANDLES_COMMAND_LINE
    };

    let app = gtk4::Application::builder()
        .application_id(APP_ID)
        .flags(flags)
        .build();
    let held_shell: Rc<RefCell<Option<RcShell>>> = Rc::new(RefCell::new(None));
    let held_cmdline = held_shell.clone();

    app.connect_command_line(move |gtk_app, cmdline| {
        let arg_strings: Vec<String> = cmdline
            .arguments()
            .into_iter()
            .skip(1)
            .map(|os| os.to_string_lossy().into_owned())
            .collect();
        let parsed = parse_cli_args(&arg_strings).ok().and_then(|a| match a {
            CliAction::LaunchGui(o) => Some(o),
            _ => None,
        });
        let mut eff = parsed.unwrap_or_else(|| opts.clone());
        if let Some(raw_deb) = eff.deb_file.take() {
            let resolved_deb = if raw_deb.is_absolute() {
                raw_deb
            } else {
                cmdline
                    .create_file_for_arg(&raw_deb)
                    .path()
                    .unwrap_or_else(|| {
                        std::env::current_dir()
                            .unwrap_or_else(|_| PathBuf::from("/"))
                            .join(&raw_deb)
                    })
            };
            eff.deb_file = Some(resolved_deb);
        }

        if let Some(existing) = held_cmdline.borrow().as_ref() {
            if let Some(aid) = &eff.app_id {
                let _ = existing.open_app_details(aid);
            } else if let Some(page) = eff.page {
                existing.navigate_to(page);
            }
            if let Some(deb_path) = eff.deb_file {
                existing.prompt_and_install_local_deb(deb_path);
            }
            existing.window().present();
            return 0;
        }

        let settings_store = SettingsStore::default_user_store();
        let cache_store = VersionedCacheStore::default_user_store();
        let cache_dir = cache_store.cache_dir().to_path_buf();
        let backends = default_host_backends(&cache_dir);

        match AppCenterShell::build_with_backends(
            gtk_app,
            backends,
            settings_store,
            cache_dir,
            eff.page.unwrap_or(AppPage::Home),
            eff.window_size,
        ) {
            Ok(shell) => {
                if let Some(aid) = &eff.app_id {
                    let _ = shell.open_app_details(aid);
                }
                shell.window().present();
                if let Some(deb_path) = eff.deb_file {
                    shell.prompt_and_install_local_deb(deb_path);
                }

                if let Some(shot_path) = eff.screenshot_out.clone() {
                    let shell_shot = shell.clone();
                    let auto_close = eff.quit_after_ms.is_none();
                    let delay_ms = eff
                        .quit_after_ms
                        .map(|ms| ms.saturating_sub(250).max(500))
                        .unwrap_or(900);
                    gtk4::glib::timeout_add_local(Duration::from_millis(delay_ms), move || {
                        if let Some(parent) = shot_path.parent() {
                            if !parent.as_os_str().is_empty() {
                                let _ = std::fs::create_dir_all(parent);
                            }
                        }
                        let gwin = shell_shot.window();
                        let paintable = gtk4::WidgetPaintable::new(Some(&gwin));
                        let w = gwin.width().max(1) as f64;
                        let h = gwin.height().max(1) as f64;
                        let snap = gtk4::Snapshot::new();
                        gtk4::gdk::prelude::PaintableExt::snapshot(&paintable, &snap, w, h);
                        if let Some(node) = snap.to_node() {
                            let renderer = gtk4::gsk::CairoRenderer::new();
                            if renderer.realize(gwin.surface().as_ref()).is_ok() {
                                let tex = renderer.render_texture(&node, None);
                                let _ =
                                    gtk4::gdk::prelude::TextureExt::save_to_png(&tex, &shot_path);
                                renderer.unrealize();
                            }
                        }
                        if auto_close {
                            gwin.close();
                        }
                        gtk4::glib::ControlFlow::Break
                    });
                }

                if let Some(ms) = eff.quit_after_ms {
                    let shell_quit = shell.clone();
                    gtk4::glib::timeout_add_local(Duration::from_millis(ms), move || {
                        shell_quit.window().close();
                        gtk4::glib::ControlFlow::Break
                    });
                }

                *held_cmdline.borrow_mut() = Some(shell);
                0
            }
            Err(e) => {
                eprintln!("Error initializing Mutara App Center UI: {e}");
                1
            }
        }
    });

    let raw_args: Vec<String> = std::env::args().collect();
    let code = app.run_with_args(&raw_args);
    if let Some(shell) = held_shell.borrow_mut().take() {
        shell.shutdown();
    }
    if code == gtk4::glib::ExitCode::SUCCESS {
        0
    } else {
        1
    }
}

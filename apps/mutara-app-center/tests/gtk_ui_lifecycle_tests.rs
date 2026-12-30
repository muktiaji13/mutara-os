// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use gtk4::glib;
use gtk4::prelude::*;
use mutara_app_center::app::{active_idle_timer_count, AppPage, APP_ID};
use mutara_app_center::catalog::schema::CatalogCategory;
use mutara_app_center::config::settings::SettingsStore;
use mutara_app_center::error::AppCenterError;
use mutara_app_center::package::backend::PackageBackend;
use mutara_app_center::package::model::{
    BackendIndex, BackendKind, BackendMutation, BackendStatus, CancelToken, InstallState,
    MutationOutcome, OriginNote, PackageDetails, PackageKind, PackageRecord, PackageUpdate,
    ProgressPhase, ProgressUpdate,
};
use mutara_app_center::ui::AppCenterShell;
use std::collections::HashSet;
use std::fs;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

struct StressFixtureBackend {
    kind: BackendKind,
    installed: Mutex<HashSet<String>>,
}

impl StressFixtureBackend {
    fn new(kind: BackendKind, initial: &[&str]) -> Self {
        Self {
            kind,
            installed: Mutex::new(initial.iter().map(|s| (*s).to_string()).collect()),
        }
    }
}

impl PackageBackend for StressFixtureBackend {
    fn kind(&self) -> BackendKind {
        self.kind
    }

    fn is_available(&self) -> bool {
        true
    }

    fn status_summary(&self) -> BackendStatus {
        BackendStatus {
            backend: self.kind,
            available: true,
            configured_sources: if self.kind == BackendKind::Apt {
                vec!["jammy-universe".to_string(), "mutara-apt-repo".to_string()]
            } else {
                vec![self.kind.as_str().to_string()]
            },
            requires_setup_note: None,
        }
    }

    fn load_index(&self) -> Result<BackendIndex, AppCenterError> {
        let inst = self.installed.lock().unwrap();
        let mut packages = Vec::new();
        if self.kind == BackendKind::Apt {
            packages.push(PackageRecord {
                backend: BackendKind::Apt,
                package_id: "dolphin".to_string(),
                app_id: None,
                display_name: "Dolphin".to_string(),
                summary: "KDE file manager".to_string(),
                description: "Split-pane file manager".to_string(),
                version: "4:21.12.3-0ubuntu1".to_string(),
                repository: "jammy-universe".to_string(),
                license: Some("GPL-2.0-or-later".to_string()),
                homepage: Some("https://apps.kde.org/dolphin/".to_string()),
                developer: Some("KDE Community".to_string()),
                categories: vec!["File Management".to_string()],
                icon_name: Some("system-file-manager".to_string()),
                icon_path: None,
                screenshots: Vec::new(),
                download_size_bytes: Some(4_200_000),
                installed_size_bytes: Some(15_000_000),
                dependencies: vec!["libc6".to_string()],
                kind: PackageKind::DesktopApp,
                origin_note: OriginNote::None,
                install_state: if inst.contains("dolphin") {
                    InstallState::Installed {
                        version: "4:21.12.3-0ubuntu1".to_string(),
                    }
                } else {
                    InstallState::NotInstalled
                },
                user_scope: false,
            });
            packages.push(PackageRecord {
                backend: BackendKind::Apt,
                package_id: "geany".to_string(),
                app_id: None,
                display_name: "Geany".to_string(),
                summary: "Lightweight IDE".to_string(),
                description: "Fast GTK IDE".to_string(),
                version: "2.0-1".to_string(),
                repository: "jammy-universe".to_string(),
                license: Some("GPL-2.0-or-later".to_string()),
                homepage: Some("https://www.geany.org/".to_string()),
                developer: Some("Geany Team".to_string()),
                categories: vec!["Development".to_string()],
                icon_name: Some("geany".to_string()),
                icon_path: None,
                screenshots: Vec::new(),
                download_size_bytes: None,
                installed_size_bytes: None,
                dependencies: Vec::new(),
                kind: PackageKind::DesktopApp,
                origin_note: OriginNote::None,
                install_state: InstallState::UpdateAvailable {
                    installed: "1.38-1".to_string(),
                    available: "2.0-1".to_string(),
                },
                user_scope: false,
            });
            // Synthetic long-width entries to catch horizontal window-stretch regressions!
            for idx in 0..120 {
                let long_suffix =
                    "extremely-long-repository-package-description-token-without-spaces".repeat(3);
                packages.push(PackageRecord {
                    backend: BackendKind::Apt,
                    package_id: format!("mutara-stress-pkg-{idx:03}"),
                    app_id: None,
                    display_name: format!("Long Package Name {idx} {long_suffix}"),
                    summary: format!("Summary line {long_suffix}"),
                    description: format!("Detailed description {long_suffix}"),
                    version: "1.0.0-long-epoch-metadata-revision-ubuntu22.04".to_string(),
                    repository: "https://example.invalid/very/long/repo/path/name".to_string(),
                    license: None,
                    homepage: None,
                    developer: None,
                    categories: vec!["Utilities".to_string()],
                    icon_name: None,
                    icon_path: None,
                    screenshots: Vec::new(),
                    download_size_bytes: None,
                    installed_size_bytes: None,
                    dependencies: Vec::new(),
                    kind: PackageKind::DesktopApp,
                    origin_note: OriginNote::None,
                    install_state: InstallState::NotInstalled,
                    user_scope: false,
                });
            }
        }

        Ok(BackendIndex {
            backend: Some(self.kind),
            packages,
            configured_sources: vec!["jammy-universe".to_string(), "mutara-apt-repo".to_string()],
        })
    }

    fn list_installed(&self) -> Result<Vec<PackageRecord>, AppCenterError> {
        Ok(self
            .load_index()?
            .packages
            .into_iter()
            .filter(|p| p.install_state.is_installed())
            .collect())
    }

    fn list_updates(&self) -> Result<Vec<PackageUpdate>, AppCenterError> {
        let mut out = Vec::new();
        for p in self.load_index()?.packages {
            if let InstallState::UpdateAvailable {
                installed,
                available,
            } = p.install_state
            {
                out.push(PackageUpdate {
                    backend: self.kind,
                    package_id: p.package_id,
                    display_name: p.display_name,
                    installed_version: installed,
                    available_version: available,
                    repository: p.repository,
                    user_scope: false,
                });
            }
        }
        Ok(out)
    }

    fn get_details(&self, package_id: &str) -> Result<Option<PackageDetails>, AppCenterError> {
        Ok(self
            .load_index()?
            .packages
            .into_iter()
            .find(|p| p.package_id == package_id)
            .map(|record| PackageDetails {
                record,
                reverse_dependencies: Vec::new(),
                runtime: None,
            }))
    }

    fn execute_mutation(
        &self,
        op: BackendMutation,
        _cancel: &CancelToken,
        progress: &mut dyn FnMut(ProgressUpdate),
    ) -> Result<MutationOutcome, AppCenterError> {
        progress(ProgressUpdate {
            phase: ProgressPhase::Downloading,
            percent: Some(50.0),
            message: "Downloading...".to_string(),
            can_cancel: true,
        });
        if let BackendMutation::Install { package_id, .. } = op {
            self.installed.lock().unwrap().insert(package_id);
        }
        Ok(MutationOutcome {
            summary: "Completed".to_string(),
            log_lines: vec!["Completed mock transaction".to_string()],
        })
    }
}

fn pump_until(ctx: &glib::MainContext, timeout: Duration, mut pred: impl FnMut() -> bool) {
    let deadline = Instant::now() + timeout;
    while !pred() && Instant::now() < deadline {
        while ctx.iteration(false) {}
        std::thread::sleep(Duration::from_millis(8));
    }
    while ctx.iteration(false) {}
}

fn main() {
    if std::env::var_os("GSK_RENDERER").is_none() {
        std::env::set_var("GSK_RENDERER", "cairo");
    }
    gtk4::init().expect("Xvfb GTK4 init must succeed");

    let nanos = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap_or_default()
        .as_nanos();
    let base = std::env::temp_dir().join(format!("mutara-ac-ui-test-{nanos}"));
    let cfg_dir = base.join("config");
    let cache_dir = base.join("cache");
    fs::create_dir_all(&cfg_dir).unwrap();
    fs::create_dir_all(&cache_dir).unwrap();

    let app = gtk4::Application::builder()
        .application_id(APP_ID)
        .flags(gtk4::gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gtk4::gio::Cancellable::NONE).unwrap();

    let backends: Vec<Arc<dyn PackageBackend>> = vec![
        Arc::new(StressFixtureBackend::new(
            BackendKind::Apt,
            &["dolphin", "geany"],
        )),
        Arc::new(StressFixtureBackend::new(BackendKind::Mutara, &[])),
    ];

    let shell = AppCenterShell::build_with_backends(
        &app,
        backends,
        SettingsStore::new(cfg_dir),
        cache_dir,
        AppPage::Home,
        Some((800, 600)),
    )
    .expect("UI shell must build under Xvfb");

    let win = shell.window();
    win.present();
    let ctx = glib::MainContext::default();
    pump_until(&ctx, Duration::from_secs(2), || {
        shell.installed_visible_count() > 0 && win.width() > 0
    });

    // Regression lock: long package titles/URLs must NEVER cause self-elongating minimum width!
    let (min_req, _nat_req) = win.preferred_size();
    assert!(
        min_req.width() <= 680,
        "Minimum window width grew to {}px (regression of self-stretching VM bug!)",
        min_req.width()
    );
    assert!(
        min_req.height() <= 480,
        "Minimum window height grew to {}px",
        min_req.height()
    );
    assert!(
        win.is_resizable(),
        "Window must stay resizable for VM & maximize"
    );

    // Verify all 8 stack pages + stress search + resize/maximize/fullscreen transitions
    assert!(
        shell.is_quick_search_visible_for_test(),
        "Topbar quick_search should be visible on Home page"
    );
    shell.navigate_to(AppPage::Search);
    assert_eq!(shell.current_page_name(), "search");
    assert!(
        !shell.is_quick_search_visible_for_test(),
        "Topbar quick_search must hide on Search page to avoid duplicate search bars"
    );

    // Regression lock (AC-01): Install .deb FileChooserNative must stay retained after function returns!
    shell.open_deb_chooser_for_test();
    pump_until(&ctx, Duration::from_millis(80), || false);
    assert!(
        shell.has_retained_deb_chooser_for_test(),
        "FileChooserNative was dropped prematurely (<1s portal close bug!)"
    );
    shell.close_deb_chooser_for_test();
    assert!(!shell.has_retained_deb_chooser_for_test());
    let stress_hits = shell.set_search_query_immediate("mutara-stress-pkg");
    assert!(stress_hits >= 100);
    pump_until(&ctx, Duration::from_millis(250), || false);
    let (min_after_search, _) = win.preferred_size();
    assert!(
        min_after_search.width() <= 680,
        "Search cards elongated minimum width to {}px",
        min_after_search.width()
    );

    shell.navigate_to(AppPage::Categories);
    let eco_hits = shell.select_category(CatalogCategory::MutaraEcosystem);
    assert!(eco_hits >= 5);

    assert!(shell.open_app_details("org.kde.dolphin"));
    assert_eq!(shell.current_page_name(), "details");

    shell.navigate_to(AppPage::Installed);
    assert!(shell.installed_visible_count() >= 1);

    shell.navigate_to(AppPage::Updates);
    shell.navigate_to(AppPage::Queue);
    shell.navigate_to(AppPage::Settings);
    pump_until(&ctx, Duration::from_millis(200), || false);

    // Verify maximize & fullscreen toggle succeed without crashing or locking
    win.maximize();
    pump_until(&ctx, Duration::from_millis(120), || false);
    win.unmaximize();
    win.fullscreen();
    pump_until(&ctx, Duration::from_millis(120), || false);
    win.unfullscreen();
    pump_until(&ctx, Duration::from_millis(120), || false);

    assert_eq!(active_idle_timer_count(), 0);

    win.close();
    shell.shutdown();
    let _ = fs::remove_dir_all(&base);
    println!("mutara-app-center GTK4 lifecycle & anti-stretch tests PASSED.");
}

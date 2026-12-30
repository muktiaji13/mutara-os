// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

pub mod app_details;
pub mod categories;
pub mod home;
pub mod icons;
pub mod installed;
pub mod queue;
pub mod search;
pub mod settings;
pub mod theme;
pub mod updates;
pub mod widgets;

use crate::app::{AppPage, APP_NAME};
use crate::catalog::cache::VersionedCacheStore;
use crate::catalog::loader::{fetch_and_cache_public_catalog, load_effective_catalog};
use crate::catalog::schema::CatalogCategory;
use crate::config::settings::{AppSettings, SettingsStore};
use crate::error::AppCenterError;
use crate::package::apt::MUTARA_APT_SOURCE_NAME;
use crate::package::backend::PackageBackend;
use crate::package::manager::OperationManager;
use crate::package::model::{
    BackendIndex, BackendKind, BackendMutation, BackendStatus, InstallState, OriginNote,
    PackageUpdate,
};
use crate::package::operation::{OperationEvent, OperationId};
use crate::search::engine::SearchEngine;
use crate::search::merger::{merge_catalog_and_backends, AppSourceOption, UnifiedAppEntry};
use crate::security::validation::{prepare_local_deb_for_helper, validate_https_url};
use crate::ui::app_details::AppDetailsView;
use crate::ui::categories::CategoriesView;
use crate::ui::home::HomeView;
use crate::ui::icons::VectorIcon;
use crate::ui::installed::InstalledView;
use crate::ui::queue::QueueView;
use crate::ui::search::SearchView;
use crate::ui::settings::SettingsView;
use crate::ui::theme::load_mutara_app_center_css;
use crate::ui::updates::UpdatesView;
use crate::ui::widgets::{make_badge, show_confirm_modal, CardCallbacks};
use gtk4::gio::prelude::AppInfoExt;
use gtk4::glib;
use gtk4::prelude::*;
use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::rc::{Rc, Weak};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::mpsc::{self, Receiver};
use std::sync::Arc;
use std::thread;
use std::time::Duration;

static IDLE_RECURRING_TIMER_COUNT: AtomicUsize = AtomicUsize::new(0);

pub fn current_idle_timer_count() -> usize {
    IDLE_RECURRING_TIMER_COUNT.load(Ordering::SeqCst)
}

pub fn plan_update_all_mutations(
    backends: &[Arc<dyn PackageBackend>],
    updates: &[PackageUpdate],
) -> Vec<(String, BackendKind, BackendMutation)> {
    let mut out = Vec::new();
    for b in backends {
        if !b.is_available() {
            continue;
        }
        match b.kind() {
            BackendKind::Flatpak => {
                let has_system = updates
                    .iter()
                    .any(|u| u.backend == BackendKind::Flatpak && !u.user_scope);
                let has_user = updates
                    .iter()
                    .any(|u| u.backend == BackendKind::Flatpak && u.user_scope);
                if has_system {
                    out.push((
                        "Update System Flatpaks".to_string(),
                        BackendKind::Flatpak,
                        BackendMutation::UpdateAll { user_scope: false },
                    ));
                }
                if has_user {
                    out.push((
                        "Update User Flatpaks".to_string(),
                        BackendKind::Flatpak,
                        BackendMutation::UpdateAll { user_scope: true },
                    ));
                }
            }
            other => {
                if updates.iter().any(|u| u.backend == other) {
                    out.push((
                        format!("Update All ({})", other.display_label()),
                        other,
                        BackendMutation::UpdateAll { user_scope: false },
                    ));
                }
            }
        }
    }
    out
}

fn extract_index_updates(indices: &[BackendIndex]) -> Vec<PackageUpdate> {
    let mut out = Vec::new();
    for idx in indices {
        for p in &idx.packages {
            if let InstallState::UpdateAvailable {
                installed,
                available,
            } = &p.install_state
            {
                out.push(PackageUpdate {
                    backend: p.backend,
                    package_id: p.package_id.clone(),
                    display_name: p.display_name.clone(),
                    installed_version: installed.clone(),
                    available_version: available.clone(),
                    repository: p.repository.clone(),
                    user_scope: p.user_scope,
                });
            }
        }
    }
    out
}

struct AsyncIndexPayload {
    generation: u64,
    engine: SearchEngine,
    index_updates: Vec<PackageUpdate>,
    statuses: Vec<BackendStatus>,
}

pub type RcShell = Rc<AppCenterController>;

pub struct AppCenterShell;

pub struct AppCenterController {
    window: gtk4::ApplicationWindow,
    toast_revealer: gtk4::Revealer,
    toast_label: gtk4::Label,
    toast_hide_src: RefCell<Option<glib::SourceId>>,
    stack: gtk4::Stack,
    page_title_lbl: gtk4::Label,
    quick_search: gtk4::SearchEntry,
    topbar_queue_btn: gtk4::Button,
    fullscreen_btn: gtk4::Button,
    deb_chooser_hold: RefCell<Option<gtk4::FileChooserNative>>,
    repo_status_badge: gtk4::Label,
    updates_pill: gtk4::Label,
    queue_pill: gtk4::Label,
    nav_buttons: HashMap<AppPage, gtk4::Button>,
    previous_page: Cell<AppPage>,
    backends: Vec<Arc<dyn PackageBackend>>,
    backend_statuses: RefCell<Vec<BackendStatus>>,
    settings_store: SettingsStore,
    settings: RefCell<AppSettings>,
    had_corrupt_settings: Cell<bool>,
    cache_dir: PathBuf,
    engine: RefCell<SearchEngine>,
    updates_cache: RefCell<Vec<PackageUpdate>>,
    reload_generation: Cell<u64>,
    pending_remote_update_check: Cell<bool>,
    op_manager: OperationManager,
    op_rx: RefCell<Receiver<OperationEvent>>,
    pump_active: Cell<bool>,
    home_view: HomeView,
    search_view: SearchView,
    categories_view: CategoriesView,
    details_view: AppDetailsView,
    installed_view: InstalledView,
    updates_view: UpdatesView,
    queue_view: QueueView,
    settings_view: SettingsView,
}

impl AppCenterShell {
    pub fn build_with_backends(
        app: &gtk4::Application,
        backends: Vec<Arc<dyn PackageBackend>>,
        settings_store: SettingsStore,
        cache_dir: PathBuf,
        initial_page: AppPage,
        window_size_override: Option<(i32, i32)>,
    ) -> Result<RcShell, AppCenterError> {
        load_mutara_app_center_css();

        let settings_report = match settings_store.load() {
            Ok(rep) => rep,
            Err(e) => crate::config::settings::SettingsLoadReport {
                settings: AppSettings::default(),
                warnings: vec![format!("Settings warning ({e}); using safe defaults.")],
                had_corrupt_existing: false,
            },
        };
        let initial_settings = settings_report.settings;

        let catalog_res = load_effective_catalog(&cache_dir)?;
        let initial_merged = merge_catalog_and_backends(
            &catalog_res.document,
            &[],
            initial_settings.source_preference,
        );
        let engine = SearchEngine::new(initial_merged);
        let initial_statuses: Vec<BackendStatus> = backends
            .iter()
            .map(|b| {
                let avail = b.is_available();
                BackendStatus {
                    backend: b.kind(),
                    available: avail,
                    configured_sources: Vec::new(),
                    requires_setup_note: if avail {
                        None
                    } else {
                        Some(format!("{} is inactive.", b.kind().display_label()))
                    },
                }
            })
            .collect();
        let (op_manager, op_rx) = OperationManager::spawn(backends.clone());

        let (def_w, def_h) = window_size_override.unwrap_or_else(|| {
            gtk4::gdk::Display::default()
                .and_then(|d| d.monitors().item(0))
                .and_downcast::<gtk4::gdk::Monitor>()
                .map(|m| {
                    let g = m.geometry();
                    (
                        (g.width() - 80).clamp(760, 1060),
                        (g.height() - 80).clamp(500, 680),
                    )
                })
                .unwrap_or((1020, 660))
        });

        let window = gtk4::ApplicationWindow::builder()
            .application(app)
            .title(APP_NAME)
            .default_width(def_w)
            .default_height(def_h)
            .resizable(true)
            .build();
        window.set_size_request(620, 420);
        window.add_css_class("mutara-appcenter-window");

        let weak_slot: Rc<RefCell<Weak<AppCenterController>>> = Rc::new(RefCell::new(Weak::new()));

        {
            let ws_close = weak_slot.clone();
            window.connect_close_request(move |_| {
                if let Some(ctrl) = ws_close.borrow().upgrade() {
                    if ctrl.op_manager.has_non_cancellable_active() {
                        ctrl.show_toast(
                            "Wait for the active package database commit to finish before closing.",
                        );
                        return glib::Propagation::Stop;
                    }
                    ctrl.op_manager.cancel_all_cancellable();
                    ctrl.op_manager.shutdown();
                }
                glib::Propagation::Proceed
            });
        }

        let on_pick_cat = {
            let ws = weak_slot.clone();
            Rc::new(move |cat: CatalogCategory| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    let _ = ctrl.select_category(cat);
                    ctrl.navigate_to(AppPage::Categories);
                }
            })
        };
        let on_open_updates = {
            let ws = weak_slot.clone();
            Rc::new(move || {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.navigate_to(AppPage::Updates);
                }
            })
        };
        let home_view = HomeView::new(on_pick_cat, on_open_updates);

        let search_view = {
            let ws = weak_slot.clone();
            SearchView::new(Rc::new(move || {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.refresh_search_only();
                }
            }))
        };
        search_view.set_show_all_packages(initial_settings.show_all_packages);

        let categories_view = {
            let ws = weak_slot.clone();
            CategoriesView::new(Rc::new(move |cat| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    let _ = ctrl.select_category(cat);
                }
            }))
        };

        let details_view = {
            let ws_back = weak_slot.clone();
            let ws_launch = weak_slot.clone();
            let ws_inst = weak_slot.clone();
            let ws_rem = weak_slot.clone();
            let ws_upd = weak_slot.clone();
            AppDetailsView::new(
                Rc::new(move || {
                    if let Some(ctrl) = ws_back.borrow().upgrade() {
                        ctrl.navigate_to(ctrl.previous_page.get());
                    }
                }),
                Rc::new(move |entry| {
                    if let Some(ctrl) = ws_launch.borrow().upgrade() {
                        ctrl.launch_app_entry(&entry);
                    }
                }),
                Rc::new(move |entry, src| {
                    if let Some(ctrl) = ws_inst.borrow().upgrade() {
                        ctrl.prompt_and_install(entry, src);
                    }
                }),
                Rc::new(move |entry, src| {
                    if let Some(ctrl) = ws_rem.borrow().upgrade() {
                        ctrl.prompt_and_remove(entry, src);
                    }
                }),
                Rc::new(move |entry, src| {
                    if let Some(ctrl) = ws_upd.borrow().upgrade() {
                        ctrl.enqueue_update_one(
                            &entry.name,
                            src.backend,
                            &src.package_id,
                            src.user_scope,
                        );
                    }
                }),
            )
        };

        let installed_view = {
            let ws = weak_slot.clone();
            InstalledView::new(Rc::new(move || {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.refresh_installed_only();
                }
            }))
        };

        let updates_view = {
            let ws_ref = weak_slot.clone();
            let ws_all = weak_slot.clone();
            UpdatesView::new(
                Rc::new(move || {
                    if let Some(ctrl) = ws_ref.borrow().upgrade() {
                        ctrl.enqueue_refresh_metadata();
                    }
                }),
                Rc::new(move || {
                    if let Some(ctrl) = ws_all.borrow().upgrade() {
                        ctrl.prompt_and_update_all();
                    }
                }),
            )
        };

        let queue_view = QueueView::new();

        let settings_view = {
            let ws_save = weak_slot.clone();
            let ws_apt = weak_slot.clone();
            let ws_fh = weak_slot.clone();
            let ws_cat = weak_slot.clone();
            let ws_clr = weak_slot.clone();
            SettingsView::new(
                &initial_settings,
                Rc::new(move |new_cfg| {
                    if let Some(ctrl) = ws_save.borrow().upgrade() {
                        ctrl.apply_and_save_settings(new_cfg);
                    }
                }),
                Rc::new(move || {
                    if let Some(ctrl) = ws_apt.borrow().upgrade() {
                        ctrl.prompt_and_enable_mutara_apt_repo();
                    }
                }),
                Rc::new(move |user_scope| {
                    if let Some(ctrl) = ws_fh.borrow().upgrade() {
                        ctrl.prompt_and_enable_flathub(user_scope);
                    }
                }),
                Rc::new(move |url| {
                    if let Some(ctrl) = ws_cat.borrow().upgrade() {
                        ctrl.refresh_remote_catalog(&url);
                    }
                }),
                Rc::new(move || {
                    if let Some(ctrl) = ws_clr.borrow().upgrade() {
                        ctrl.clear_metadata_cache();
                    }
                }),
            )
        };

        // Persistent 196px Mutara Left Sidebar
        let outer = gtk4::Box::new(gtk4::Orientation::Horizontal, 0);
        outer.set_hexpand(true);
        outer.set_vexpand(true);

        let sidebar = gtk4::Box::new(gtk4::Orientation::Vertical, 4);
        sidebar.set_width_request(196);
        sidebar.set_hexpand(false);
        sidebar.set_vexpand(true);
        sidebar.add_css_class("mc-sidebar");

        let brand_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 10);
        brand_row.set_margin_top(4);
        brand_row.set_margin_bottom(14);
        brand_row.set_margin_start(4);
        brand_row.append(&VectorIcon::BrandLogo.widget(28, (0.945, 0.961, 0.976, 1.0)));

        let brand_text = gtk4::Box::new(gtk4::Orientation::Vertical, 1);
        let brand_t = gtk4::Label::new(Some("Mutara App Center"));
        brand_t.set_xalign(0.0);
        brand_t.add_css_class("mc-brand-title");
        let brand_s = gtk4::Label::new(Some("Software Store"));
        brand_s.set_xalign(0.0);
        brand_s.add_css_class("mc-brand-sub");
        brand_text.append(&brand_t);
        brand_text.append(&brand_s);
        brand_row.append(&brand_text);
        sidebar.append(&brand_row);

        let nav_items = [
            (AppPage::Home, "Discover", VectorIcon::Discover),
            (AppPage::Search, "Search", VectorIcon::Search),
            (AppPage::Categories, "Categories", VectorIcon::Categories),
            (AppPage::Installed, "Installed", VectorIcon::Installed),
            (AppPage::Updates, "Updates", VectorIcon::Updates),
            (AppPage::Queue, "Queue", VectorIcon::Queue),
            (AppPage::Settings, "Settings", VectorIcon::Settings),
        ];

        let updates_pill = gtk4::Label::new(None);
        updates_pill.add_css_class("mc-nav-pill");
        updates_pill.set_visible(false);

        let queue_pill = gtk4::Label::new(None);
        queue_pill.add_css_class("mc-nav-pill");
        queue_pill.set_visible(false);

        let mut nav_buttons = HashMap::new();
        for (page, title, icon) in nav_items {
            let btn = gtk4::Button::new();
            btn.add_css_class("mc-nav-btn");
            let row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
            row.append(&icon.widget(15, (0.796, 0.835, 0.882, 0.9)));
            let lbl = gtk4::Label::new(Some(title));
            lbl.set_xalign(0.0);
            lbl.set_hexpand(true);
            row.append(&lbl);
            if page == AppPage::Updates {
                row.append(&updates_pill);
            } else if page == AppPage::Queue {
                row.append(&queue_pill);
            }
            btn.set_child(Some(&row));

            let ws = weak_slot.clone();
            btn.connect_clicked(move |_| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.navigate_to(page);
                }
            });
            sidebar.append(&btn);
            nav_buttons.insert(page, btn);
        }

        let sidebar_spacer = gtk4::Box::new(gtk4::Orientation::Vertical, 0);
        sidebar_spacer.set_vexpand(true);
        sidebar.append(&sidebar_spacer);

        let repo_status_badge = make_badge("APT Ready", "mc-badge");
        repo_status_badge.set_halign(gtk4::Align::Start);
        repo_status_badge.set_margin_start(4);
        repo_status_badge.set_margin_bottom(4);
        sidebar.append(&repo_status_badge);

        // Right Workspace Column
        let workspace = gtk4::Box::new(gtk4::Orientation::Vertical, 0);
        workspace.set_hexpand(true);
        workspace.set_vexpand(true);
        workspace.add_css_class("mc-workspace");

        let topbar = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        topbar.add_css_class("mc-topbar");

        let page_title_lbl = gtk4::Label::new(Some("Discover"));
        page_title_lbl.add_css_class("mc-page-title");
        page_title_lbl.set_xalign(0.0);
        page_title_lbl.set_max_width_chars(24);
        page_title_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        topbar.append(&page_title_lbl);

        let quick_search = gtk4::SearchEntry::new();
        quick_search.add_css_class("mc-search");
        quick_search.set_hexpand(true);
        quick_search.set_width_chars(1);
        quick_search.set_placeholder_text(Some("Search apps or packages (Enter)..."));
        {
            let ws = weak_slot.clone();
            quick_search.connect_activate(move |entry| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    let _ = ctrl.set_search_query_immediate(&entry.text());
                    ctrl.navigate_to(AppPage::Search);
                }
            });
        }
        topbar.append(&quick_search);

        let topbar_queue_btn = gtk4::Button::with_label("Queue");
        topbar_queue_btn.add_css_class("mc-queue-pill");
        topbar_queue_btn.set_visible(false);
        {
            let ws = weak_slot.clone();
            topbar_queue_btn.connect_clicked(move |_| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.navigate_to(AppPage::Queue);
                }
            });
        }
        topbar.append(&topbar_queue_btn);

        let install_deb_btn = gtk4::Button::with_label("Install .deb");
        install_deb_btn.add_css_class("mc-btn");
        install_deb_btn.set_tooltip_text(Some("Install a local Debian/Ubuntu .deb package"));
        {
            let ws = weak_slot.clone();
            install_deb_btn.connect_clicked(move |_| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.choose_and_install_local_deb();
                }
            });
        }
        topbar.append(&install_deb_btn);

        let refresh_btn = gtk4::Button::with_label("Refresh");
        refresh_btn.add_css_class("mc-btn");
        {
            let ws = weak_slot.clone();
            refresh_btn.connect_clicked(move |_| {
                if let Some(ctrl) = ws.borrow().upgrade() {
                    ctrl.enqueue_refresh_metadata();
                }
            });
        }
        topbar.append(&refresh_btn);

        let fullscreen_btn = gtk4::Button::with_label("Fullscreen");
        fullscreen_btn.add_css_class("mc-btn-ghost");
        fullscreen_btn.set_tooltip_text(Some("Toggle Fullscreen (F11)"));
        {
            let win_fs = window.clone();
            fullscreen_btn.connect_clicked(move |_| {
                if win_fs.is_fullscreen() {
                    win_fs.unfullscreen();
                } else {
                    win_fs.fullscreen();
                }
            });
        }
        {
            let fs_btn_sync = fullscreen_btn.clone();
            window.connect_fullscreened_notify(move |win_state| {
                if win_state.is_fullscreen() {
                    fs_btn_sync.set_label("Windowed");
                } else {
                    fs_btn_sync.set_label("Fullscreen");
                }
            });
        }
        topbar.append(&fullscreen_btn);
        workspace.append(&topbar);

        {
            let win_key = window.clone();
            let key_ctrl = gtk4::EventControllerKey::new();
            key_ctrl.connect_key_pressed(move |_, key, _, _| {
                if key == gtk4::gdk::Key::F11 {
                    if win_key.is_fullscreen() {
                        win_key.unfullscreen();
                    } else {
                        win_key.fullscreen();
                    }
                    glib::Propagation::Stop
                } else {
                    glib::Propagation::Proceed
                }
            });
            window.add_controller(key_ctrl);
        }

        // Inline Dismissible Notification Banner (pure GTK4, zero libadwaita)
        let toast_revealer = gtk4::Revealer::new();
        toast_revealer.set_transition_type(gtk4::RevealerTransitionType::SlideDown);
        toast_revealer.set_reveal_child(false);
        let toast_bar = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        toast_bar.add_css_class("mc-toast-bar");
        let toast_label = gtk4::Label::new(None);
        toast_label.set_xalign(0.0);
        toast_label.set_width_chars(1);
        toast_label.set_hexpand(true);
        toast_label.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        toast_label.add_css_class("mc-muted");
        let toast_close_btn = gtk4::Button::with_label("Dismiss");
        toast_close_btn.add_css_class("mc-btn-ghost");
        {
            let rev_c = toast_revealer.clone();
            toast_close_btn.connect_clicked(move |_| rev_c.set_reveal_child(false));
        }
        toast_bar.append(&toast_label);
        toast_bar.append(&toast_close_btn);
        toast_revealer.set_child(Some(&toast_bar));
        workspace.append(&toast_revealer);

        let stack = gtk4::Stack::new();
        stack.set_hhomogeneous(false);
        stack.set_vhomogeneous(false);
        stack.set_hexpand(true);
        stack.set_vexpand(true);
        stack.add_named(&home_view.root, Some(AppPage::Home.stack_name()));
        stack.add_named(&search_view.root, Some(AppPage::Search.stack_name()));
        stack.add_named(
            &categories_view.root,
            Some(AppPage::Categories.stack_name()),
        );
        stack.add_named(&details_view.root, Some(AppPage::AppDetails.stack_name()));
        stack.add_named(&installed_view.root, Some(AppPage::Installed.stack_name()));
        stack.add_named(&updates_view.root, Some(AppPage::Updates.stack_name()));
        stack.add_named(&queue_view.root, Some(AppPage::Queue.stack_name()));
        stack.add_named(&settings_view.root, Some(AppPage::Settings.stack_name()));
        workspace.append(&stack);

        outer.append(&sidebar);
        outer.append(&workspace);
        window.set_child(Some(&outer));

        let ctrl = Rc::new(AppCenterController {
            window,
            toast_revealer,
            toast_label,
            toast_hide_src: RefCell::new(None),
            stack,
            page_title_lbl,
            quick_search,
            topbar_queue_btn,
            fullscreen_btn,
            deb_chooser_hold: RefCell::new(None),
            repo_status_badge,
            updates_pill,
            queue_pill,
            nav_buttons,
            previous_page: Cell::new(AppPage::Home),
            backends,
            backend_statuses: RefCell::new(initial_statuses),
            settings_store,
            settings: RefCell::new(initial_settings),
            had_corrupt_settings: Cell::new(settings_report.had_corrupt_existing),
            cache_dir,
            engine: RefCell::new(engine),
            updates_cache: RefCell::new(Vec::new()),
            reload_generation: Cell::new(0),
            pending_remote_update_check: Cell::new(false),
            op_manager,
            op_rx: RefCell::new(op_rx),
            pump_active: Cell::new(false),
            home_view,
            search_view,
            categories_view,
            details_view,
            installed_view,
            updates_view,
            queue_view,
            settings_view,
        });
        *weak_slot.borrow_mut() = Rc::downgrade(&ctrl);

        for warn in settings_report
            .warnings
            .into_iter()
            .chain(catalog_res.warnings)
        {
            ctrl.show_toast(&warn);
        }

        ctrl.refresh_all_views();
        ctrl.navigate_to(initial_page);
        ctrl.spawn_async_index_reload();
        Ok(ctrl)
    }
}

impl AppCenterController {
    pub fn window(&self) -> gtk4::ApplicationWindow {
        self.window.clone()
    }

    pub fn show_toast(&self, msg: &str) {
        self.toast_label.set_text(msg);
        self.toast_revealer.set_reveal_child(true);
        if let Some(old) = self.toast_hide_src.borrow_mut().take() {
            old.remove();
        }
        let rev = self.toast_revealer.clone();
        let src = glib::timeout_add_local_once(Duration::from_secs(4), move || {
            rev.set_reveal_child(false);
        });
        *self.toast_hide_src.borrow_mut() = Some(src);
    }

    pub fn navigate_to(&self, page: AppPage) {
        if page != AppPage::AppDetails {
            self.previous_page.set(page);
        }
        self.stack.set_visible_child_name(page.stack_name());
        self.page_title_lbl.set_text(page.display_title());
        self.quick_search.set_visible(page != AppPage::Search);
        let _ = &self.fullscreen_btn;
        for (p, btn) in &self.nav_buttons {
            if *p == page {
                btn.add_css_class("active-nav");
            } else {
                btn.remove_css_class("active-nav");
            }
        }
    }

    pub fn current_page_name(&self) -> String {
        self.stack
            .visible_child_name()
            .map(|g| g.to_string())
            .unwrap_or_default()
    }

    pub fn set_search_query_immediate(self: &Rc<Self>, query: &str) -> usize {
        self.search_view.set_query_immediate(query);
        let cbs = self.make_card_callbacks();
        self.search_view.refresh(&self.engine.borrow(), &cbs)
    }

    pub fn select_category(self: &Rc<Self>, cat: CatalogCategory) -> usize {
        self.categories_view.set_category(cat);
        let cbs = self.make_card_callbacks();
        self.categories_view.refresh(&self.engine.borrow(), &cbs)
    }

    pub fn open_app_details(&self, app_id: &str) -> bool {
        let found = self.engine.borrow().get_by_id(app_id).cloned();
        if let Some(entry) = found {
            self.details_view.display_entry(&entry);
            self.navigate_to(AppPage::AppDetails);
            true
        } else {
            false
        }
    }

    pub fn select_details_source_index(&self, idx: usize) -> Option<String> {
        self.details_view
            .select_source_index(idx)
            .map(|s| format!("{}:{}", s.backend.as_str(), s.package_id))
    }

    pub fn trigger_install_selected_details_source(
        self: &Rc<Self>,
    ) -> Result<OperationId, AppCenterError> {
        let Some((entry, src)) = self.details_view.current_selection() else {
            return Err(AppCenterError::InvalidPackageId(
                "no application selected in details view".to_string(),
            ));
        };
        self.enqueue_mutation(
            format!("Install {} ({})", entry.name, src.backend.display_label()),
            src.backend,
            BackendMutation::Install {
                package_id: src.package_id,
                remote: Some(src.repository),
                user_scope: src.user_scope,
            },
        )
    }

    pub fn installed_visible_count(&self) -> usize {
        self.installed_view.visible_count()
    }

    pub fn updates_visible_count(&self) -> usize {
        self.updates_view.visible_count()
    }

    pub fn queue_item_count(&self) -> usize {
        self.queue_view.item_count()
    }

    pub fn open_deb_chooser_for_test(self: &Rc<Self>) {
        self.choose_and_install_local_deb();
    }

    pub fn has_retained_deb_chooser_for_test(&self) -> bool {
        self.deb_chooser_hold.borrow().is_some()
    }

    pub fn close_deb_chooser_for_test(&self) {
        if let Some(dlg) = self.deb_chooser_hold.borrow_mut().take() {
            dlg.hide();
            dlg.destroy();
        }
    }

    pub fn is_quick_search_visible_for_test(&self) -> bool {
        self.quick_search.is_visible()
    }

    pub fn shutdown(&self) {
        self.op_manager.shutdown();
    }

    fn make_card_callbacks(self: &Rc<Self>) -> CardCallbacks {
        let wk_d = Rc::downgrade(self);
        let wk_i = Rc::downgrade(self);
        let wk_l = Rc::downgrade(self);
        CardCallbacks {
            on_open_details: Rc::new(move |app_id: String| {
                if let Some(ctrl) = wk_d.upgrade() {
                    let _ = ctrl.open_app_details(&app_id);
                }
            }),
            on_quick_install: Rc::new(move |entry, src| {
                if let Some(ctrl) = wk_i.upgrade() {
                    ctrl.prompt_and_install(entry, src);
                }
            }),
            on_quick_launch: Rc::new(move |entry| {
                if let Some(ctrl) = wk_l.upgrade() {
                    ctrl.launch_app_entry(&entry);
                }
            }),
        }
    }

    fn make_open_details_cb(self: &Rc<Self>) -> Rc<dyn Fn(String)> {
        let weak = Rc::downgrade(self);
        Rc::new(move |app_id: String| {
            if let Some(ctrl) = weak.upgrade() {
                let _ = ctrl.open_app_details(&app_id);
            }
        })
    }

    fn make_launch_cb(self: &Rc<Self>) -> Rc<dyn Fn(UnifiedAppEntry)> {
        let weak = Rc::downgrade(self);
        Rc::new(move |entry| {
            if let Some(ctrl) = weak.upgrade() {
                ctrl.launch_app_entry(&entry);
            }
        })
    }

    fn make_remove_cb(self: &Rc<Self>) -> Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)> {
        let weak = Rc::downgrade(self);
        Rc::new(move |entry, src| {
            if let Some(ctrl) = weak.upgrade() {
                ctrl.prompt_and_remove(entry, src);
            }
        })
    }

    fn launch_app_entry(&self, entry: &UnifiedAppEntry) {
        let desktop_candidates = [
            format!("{}.desktop", entry.id),
            format!("{}.desktop", entry.id.to_ascii_lowercase()),
            entry
                .sources
                .first()
                .map(|s| format!("{}.desktop", s.package_id))
                .unwrap_or_default(),
        ];
        for cand in desktop_candidates {
            if cand.is_empty() {
                continue;
            }
            if let Some(info) = gtk4::gio::DesktopAppInfo::new(&cand) {
                if info.launch(&[], gtk4::gio::AppLaunchContext::NONE).is_ok() {
                    self.show_toast(&format!("Launched {}.", entry.name));
                    return;
                }
            }
        }

        for src in &entry.sources {
            if !src.install_state.is_installed() {
                continue;
            }
            if src.backend == BackendKind::Flatpak {
                if Command::new("flatpak")
                    .args(["run", &src.package_id])
                    .stdin(Stdio::null())
                    .stdout(Stdio::null())
                    .stderr(Stdio::null())
                    .spawn()
                    .is_ok()
                {
                    self.show_toast(&format!("Launched {} (Flatpak).", entry.name));
                    return;
                }
            } else {
                let bin = Path::new("/usr/bin").join(&src.package_id);
                let prog = if bin.is_file() {
                    bin.to_string_lossy().into_owned()
                } else {
                    src.package_id.clone()
                };
                if Command::new(&prog)
                    .stdin(Stdio::null())
                    .stdout(Stdio::null())
                    .stderr(Stdio::null())
                    .spawn()
                    .is_ok()
                {
                    self.show_toast(&format!("Launched {}.", entry.name));
                    return;
                }
            }
        }

        self.show_toast(&format!(
            "No launchable desktop command registered for '{}'.",
            entry.name
        ));
    }

    fn choose_and_install_local_deb(self: &Rc<Self>) {
        if let Some(prev) = self.deb_chooser_hold.borrow_mut().take() {
            prev.hide();
            prev.destroy();
        }
        let dialog = gtk4::FileChooserNative::new(
            Some("Select Debian Package (.deb) to Install"),
            Some(&self.window),
            gtk4::FileChooserAction::Open,
            Some("Install"),
            Some("Cancel"),
        );
        dialog.set_modal(true);

        let filter = gtk4::FileFilter::new();
        filter.set_name(Some("Debian packages (*.deb)"));
        filter.add_pattern("*.deb");
        filter.add_pattern("*.DEB");
        filter.add_mime_type("application/vnd.debian.binary-package");
        filter.add_mime_type("application/x-deb");
        dialog.add_filter(&filter);
        dialog.set_filter(&filter);

        let all_filter = gtk4::FileFilter::new();
        all_filter.set_name(Some("All files"));
        all_filter.add_pattern("*");
        dialog.add_filter(&all_filter);

        *self.deb_chooser_hold.borrow_mut() = Some(dialog.clone());
        let weak = Rc::downgrade(self);
        dialog.connect_response(move |dlg, resp| {
            let selected = if resp == gtk4::ResponseType::Accept {
                dlg.file().and_then(|f| f.path())
            } else {
                None
            };
            if let Some(ctrl) = weak.upgrade() {
                let _ = ctrl.deb_chooser_hold.borrow_mut().take();
                if let Some(path) = selected {
                    ctrl.prompt_and_install_local_deb(path);
                }
            }
            dlg.destroy();
        });
        dialog.show();
    }

    pub fn prompt_and_install_local_deb(self: &Rc<Self>, path: PathBuf) {
        let stage_dir = self.cache_dir.join("deb-stage");
        let verified_path = match prepare_local_deb_for_helper(&path, &stage_dir, false) {
            Ok(p) => p,
            Err(e) => {
                self.show_toast(&format!("Invalid .deb package: {e}"));
                return;
            }
        };
        let verified_str = verified_path.to_string_lossy().into_owned();
        let display_str = path.to_string_lossy().into_owned();
        let fname = path
            .file_name()
            .or_else(|| verified_path.file_name())
            .and_then(|s| s.to_str())
            .unwrap_or("package.deb")
            .to_string();
        let ctrl = self.clone();
        show_confirm_modal(
            &self.window,
            &format!("Install Local Package '{fname}'"),
            &format!(
                "Install local Debian archive via APT + PolicyKit?\n\nFile: {display_str}\nDependencies will be resolved automatically from active repositories."
            ),
            "Install .deb",
            false,
            move || {
                let _ = ctrl.enqueue_mutation(
                    format!("Install {fname} (.deb)"),
                    BackendKind::Apt,
                    BackendMutation::InstallLocalDeb {
                        deb_path: verified_str.clone(),
                    },
                );
                ctrl.navigate_to(AppPage::Queue);
            },
        );
    }

    fn refresh_search_only(self: &Rc<Self>) {
        let cbs = self.make_card_callbacks();
        let _ = self.search_view.refresh(&self.engine.borrow(), &cbs);
    }

    fn refresh_installed_only(self: &Rc<Self>) {
        let open_cb = self.make_open_details_cb();
        let launch_cb = self.make_launch_cb();
        let rem_cb = self.make_remove_cb();
        let _ = self
            .installed_view
            .refresh(&self.engine.borrow(), open_cb, launch_cb, rem_cb);
    }

    fn refresh_queue_only(self: &Rc<Self>) {
        let snaps = self.op_manager.snapshots();
        let active = snaps.iter().filter(|s| !s.status.is_terminal()).count();
        if active > 0 {
            self.queue_pill.set_text(&active.to_string());
            self.queue_pill.set_visible(true);
            self.topbar_queue_btn
                .set_label(&format!("Queue: {active} active"));
            self.topbar_queue_btn.set_visible(true);
        } else {
            self.queue_pill.set_visible(false);
            self.topbar_queue_btn.set_visible(false);
        }

        let weak = Rc::downgrade(self);
        self.queue_view.refresh(
            &snaps,
            Rc::new(move |id| {
                if let Some(ctrl) = weak.upgrade() {
                    if let Err(e) = ctrl.op_manager.cancel(id) {
                        ctrl.show_toast(&e.to_string());
                    } else {
                        ctrl.refresh_queue_only();
                    }
                }
            }),
        );
    }

    fn spawn_async_index_reload(self: &Rc<Self>) {
        let generation = self.reload_generation.get().wrapping_add(1);
        self.reload_generation.set(generation);
        let backends = self.backends.clone();
        let cache_dir = self.cache_dir.clone();
        let pref = self.settings.borrow().source_preference;

        let (tx, rx) = mpsc::channel::<AsyncIndexPayload>();
        thread::spawn(move || {
            let Ok(catalog_res) = load_effective_catalog(&cache_dir) else {
                return;
            };
            let mut indices = Vec::new();
            let mut statuses = Vec::new();
            for b in &backends {
                if b.is_available() {
                    if let Ok(idx) = b.load_index() {
                        indices.push(idx);
                    }
                }
                statuses.push(b.status_summary());
            }
            let index_updates = extract_index_updates(&indices);
            let merged = merge_catalog_and_backends(&catalog_res.document, &indices, pref);
            let engine = SearchEngine::new(merged);
            let _ = tx.send(AsyncIndexPayload {
                generation,
                engine,
                index_updates,
                statuses,
            });
        });

        let weak = Rc::downgrade(self);
        glib::timeout_add_local(Duration::from_millis(12), move || {
            let Some(ctrl) = weak.upgrade() else {
                return glib::ControlFlow::Break;
            };
            match rx.try_recv() {
                Ok(payload) => {
                    if payload.generation == ctrl.reload_generation.get() {
                        *ctrl.engine.borrow_mut() = payload.engine;
                        *ctrl.backend_statuses.borrow_mut() = payload.statuses;
                        let mut merged_updates: Vec<PackageUpdate> = ctrl
                            .updates_cache
                            .borrow()
                            .iter()
                            .filter(|u| u.backend == BackendKind::Flatpak)
                            .cloned()
                            .collect();
                        merged_updates.extend(payload.index_updates);
                        *ctrl.updates_cache.borrow_mut() = merged_updates;
                        ctrl.refresh_all_views();
                    }
                    glib::ControlFlow::Break
                }
                Err(mpsc::TryRecvError::Empty) => glib::ControlFlow::Continue,
                Err(mpsc::TryRecvError::Disconnected) => glib::ControlFlow::Break,
            }
        });
    }

    fn spawn_async_remote_update_check(self: &Rc<Self>) {
        let backends = self.backends.clone();
        let (tx, rx) = mpsc::channel::<Vec<PackageUpdate>>();
        thread::spawn(move || {
            let mut updates = Vec::new();
            for b in &backends {
                if b.is_available() {
                    if let Ok(upds) = b.list_updates() {
                        updates.extend(upds);
                    }
                }
            }
            let _ = tx.send(updates);
        });

        let weak = Rc::downgrade(self);
        glib::timeout_add_local(Duration::from_millis(15), move || {
            let Some(ctrl) = weak.upgrade() else {
                return glib::ControlFlow::Break;
            };
            match rx.try_recv() {
                Ok(updates) => {
                    let count = updates.len();
                    *ctrl.updates_cache.borrow_mut() = updates;
                    ctrl.refresh_all_views();
                    ctrl.show_toast(&format!(
                        "Update check complete ({count} update(s) available)."
                    ));
                    glib::ControlFlow::Break
                }
                Err(mpsc::TryRecvError::Empty) => glib::ControlFlow::Continue,
                Err(mpsc::TryRecvError::Disconnected) => glib::ControlFlow::Break,
            }
        });
    }

    fn reload_backend_data(self: &Rc<Self>) {
        self.spawn_async_index_reload();
    }

    fn refresh_all_views(self: &Rc<Self>) {
        let cbs = self.make_card_callbacks();
        let open_cb = self.make_open_details_cb();
        let launch_cb = self.make_launch_cb();
        let rem_cb = self.make_remove_cb();
        let updates_len = self.updates_cache.borrow().len();

        if updates_len > 0 {
            self.updates_pill.set_text(&updates_len.to_string());
            self.updates_pill.set_visible(true);
        } else {
            self.updates_pill.set_visible(false);
        }

        {
            let eng = self.engine.borrow();
            self.home_view.refresh(&eng, updates_len, &cbs);
            let _ = self.search_view.refresh(&eng, &cbs);
            let _ = self.categories_view.refresh(&eng, &cbs);
            let _ = self
                .installed_view
                .refresh(&eng, open_cb, launch_cb, rem_cb);
            if let Some((cur_entry, _)) = self.details_view.current_selection() {
                if let Some(fresh) = eng.get_by_id(&cur_entry.id) {
                    self.details_view.display_entry(fresh);
                }
            }
        }

        let weak_upd = Rc::downgrade(self);
        let _ = self.updates_view.refresh(
            &self.updates_cache.borrow(),
            Rc::new(move |u: PackageUpdate| {
                if let Some(ctrl) = weak_upd.upgrade() {
                    ctrl.enqueue_update_one(
                        &u.display_name,
                        u.backend,
                        &u.package_id,
                        u.user_scope,
                    );
                }
            }),
        );

        let statuses = self.backend_statuses.borrow();
        let mutara_repo_ok = statuses.iter().any(|s| {
            s.backend == BackendKind::Apt
                && s.available
                && s.configured_sources
                    .iter()
                    .any(|src| src == MUTARA_APT_SOURCE_NAME)
        });
        if mutara_repo_ok {
            self.repo_status_badge.set_text("Mutara APT Active");
            self.repo_status_badge.remove_css_class("mc-badge");
            self.repo_status_badge.add_css_class("mc-badge-success");
        } else {
            self.repo_status_badge.set_text("Offline / APT Base");
            self.repo_status_badge.remove_css_class("mc-badge-success");
            self.repo_status_badge.add_css_class("mc-badge");
        }

        self.settings_view.refresh_backends(&statuses);
        self.refresh_queue_only();
    }

    fn enqueue_mutation(
        self: &Rc<Self>,
        title: String,
        backend: BackendKind,
        mutation: BackendMutation,
    ) -> Result<OperationId, AppCenterError> {
        let res = self.op_manager.enqueue(title, backend, mutation);
        match &res {
            Ok(_) => {
                self.refresh_queue_only();
                self.start_event_pump_if_needed();
            }
            Err(e) => self.show_toast(&e.to_string()),
        }
        res
    }

    fn start_event_pump_if_needed(self: &Rc<Self>) {
        if self.pump_active.get() {
            return;
        }
        self.pump_active.set(true);
        let ctrl = self.clone();
        let mut pulse_div: u8 = 0;
        glib::timeout_add_local(Duration::from_millis(40), move || {
            let mut saw_update = false;
            let mut saw_mutated = false;
            while let Ok(evt) = ctrl.op_rx.borrow().try_recv() {
                match evt {
                    OperationEvent::Updated(_) => saw_update = true,
                    OperationEvent::BackendMutated(_) => saw_mutated = true,
                }
            }
            if saw_mutated {
                ctrl.refresh_queue_only();
                ctrl.reload_backend_data();
            } else if saw_update {
                ctrl.refresh_queue_only();
            }

            let all_done = ctrl
                .op_manager
                .snapshots()
                .iter()
                .all(|s| s.status.is_terminal());
            if all_done {
                ctrl.pump_active.set(false);
                if ctrl.pending_remote_update_check.replace(false) {
                    ctrl.spawn_async_remote_update_check();
                }
                glib::ControlFlow::Break
            } else {
                pulse_div = pulse_div.wrapping_add(1);
                if pulse_div % 4 == 0 {
                    ctrl.queue_view.pulse_active_indeterminate();
                }
                glib::ControlFlow::Continue
            }
        });
    }

    fn prompt_and_install(self: &Rc<Self>, entry: UnifiedAppEntry, src: AppSourceOption) {
        let mut body = format!(
            "Install '{}' via {}?\n\nPackage ID: {}\nRepository: {}\nVersion: {}",
            entry.name,
            src.backend.display_label(),
            src.package_id,
            src.repository,
            src.version
        );
        if src.origin_note == OriginNote::UbuntuSnapTransition {
            body.push_str(
                "\n\nNote: This Ubuntu APT package is a transitional wrapper requiring snapd.",
            );
        }
        let ctrl = self.clone();
        show_confirm_modal(
            &self.window,
            &format!("Install {}", entry.name),
            &body,
            "Install",
            false,
            move || {
                let _ = ctrl.enqueue_mutation(
                    format!("Install {} ({})", entry.name, src.backend.display_label()),
                    src.backend,
                    BackendMutation::Install {
                        package_id: src.package_id.clone(),
                        remote: Some(src.repository.clone()),
                        user_scope: src.user_scope,
                    },
                );
                ctrl.navigate_to(AppPage::Queue);
            },
        );
    }

    fn prompt_and_remove(self: &Rc<Self>, entry: UnifiedAppEntry, src: AppSourceOption) {
        let backend_opt = self
            .backends
            .iter()
            .find(|b| b.kind() == src.backend)
            .cloned();
        let pkg_id_lookup = src.package_id.clone();
        let (tx, rx) = mpsc::channel::<Vec<String>>();
        thread::spawn(move || {
            let rev = backend_opt
                .and_then(|bk| bk.get_details(&pkg_id_lookup).ok().flatten())
                .map(|det| det.reverse_dependencies)
                .unwrap_or_default();
            let _ = tx.send(rev);
        });

        let weak = Rc::downgrade(self);
        glib::timeout_add_local(Duration::from_millis(12), move || {
            let Some(ctrl) = weak.upgrade() else {
                return glib::ControlFlow::Break;
            };
            match rx.try_recv() {
                Ok(rev_deps) => {
                    let rev_note = if rev_deps.is_empty() {
                        String::new()
                    } else {
                        format!(
                            "\n\nInstalled packages depending on this: {}",
                            rev_deps.join(", ")
                        )
                    };
                    let body = format!(
                        "Remove '{}' ({}) via {}?{}\n\nPersonal files in your home folder will remain untouched.",
                        entry.name,
                        src.package_id,
                        src.backend.display_label(),
                        rev_note
                    );
                    let ctrl_confirm = ctrl.clone();
                    let entry_name = entry.name.clone();
                    let src_bk = src.backend;
                    let src_pkg = src.package_id.clone();
                    let src_user = src.user_scope;
                    show_confirm_modal(
                        &ctrl.window,
                        &format!("Remove {}", entry.name),
                        &body,
                        "Remove",
                        true,
                        move || {
                            let _ = ctrl_confirm.enqueue_mutation(
                                format!("Remove {entry_name} ({})", src_bk.display_label()),
                                src_bk,
                                BackendMutation::Remove {
                                    package_id: src_pkg.clone(),
                                    user_scope: src_user,
                                },
                            );
                            ctrl_confirm.navigate_to(AppPage::Queue);
                        },
                    );
                    glib::ControlFlow::Break
                }
                Err(mpsc::TryRecvError::Empty) => glib::ControlFlow::Continue,
                Err(mpsc::TryRecvError::Disconnected) => glib::ControlFlow::Break,
            }
        });
    }

    fn enqueue_update_one(
        self: &Rc<Self>,
        display_name: &str,
        backend: BackendKind,
        package_id: &str,
        user_scope: bool,
    ) {
        if backend == BackendKind::Pacman {
            self.prompt_and_update_all();
            return;
        }
        let _ = self.enqueue_mutation(
            format!("Update {display_name} ({})", backend.display_label()),
            backend,
            BackendMutation::UpdateOne {
                package_id: package_id.to_string(),
                user_scope,
            },
        );
        self.navigate_to(AppPage::Queue);
    }

    fn execute_refresh_and_update_check(self: &Rc<Self>) {
        let mut enqueued_any = false;
        for b in &self.backends {
            if b.is_available()
                && b.kind() != BackendKind::Pacman
                && self
                    .enqueue_mutation(
                        format!("Refresh {} Metadata", b.kind().display_label()),
                        b.kind(),
                        BackendMutation::RefreshMetadata,
                    )
                    .is_ok()
            {
                enqueued_any = true;
            }
        }
        if enqueued_any {
            self.pending_remote_update_check.set(true);
            self.navigate_to(AppPage::Queue);
        } else {
            self.spawn_async_remote_update_check();
        }
    }

    fn enqueue_refresh_metadata(self: &Rc<Self>) {
        let has_privileged_apt = self
            .backends
            .iter()
            .any(|b| b.kind() == BackendKind::Apt && b.is_available());
        if has_privileged_apt {
            let ctrl = self.clone();
            show_confirm_modal(
                &self.window,
                "Check for Package Updates",
                "Refresh APT repository metadata (requires PolicyKit authorization) and scan active package sources for updates?",
                "Check Updates",
                false,
                move || {
                    ctrl.execute_refresh_and_update_check();
                },
            );
        } else {
            self.execute_refresh_and_update_check();
        }
    }

    fn prompt_and_update_all(self: &Rc<Self>) {
        let count = self.updates_cache.borrow().len();
        let ctrl = self.clone();
        show_confirm_modal(
            &self.window,
            "Apply Available Updates",
            &format!("Apply {count} available update(s) across your configured package managers?"),
            "Update All",
            false,
            move || {
                let planned =
                    plan_update_all_mutations(&ctrl.backends, &ctrl.updates_cache.borrow());
                for (title, kind, mutation) in planned {
                    let _ = ctrl.enqueue_mutation(title, kind, mutation);
                }
                ctrl.navigate_to(AppPage::Queue);
            },
        );
    }

    fn prompt_and_enable_mutara_apt_repo(self: &Rc<Self>) {
        let ctrl = self.clone();
        show_confirm_modal(
            &self.window,
            "Enable Mutara Official APT Repository",
            "Add the GPG-signed Mutara APT Repository (https://apt.mutaras.my.id stable main) to /etc/apt/sources.list.d/mutara.list and refresh package lists?",
            "Enable APT Repo",
            false,
            move || {
                let _ = ctrl.enqueue_mutation(
                    "Configure Mutara Official APT Repository".to_string(),
                    BackendKind::Apt,
                    BackendMutation::ConfigureMutaraAptRepo,
                );
                ctrl.navigate_to(AppPage::Queue);
            },
        );
    }

    fn prompt_and_enable_flathub(self: &Rc<Self>, user_scope: bool) {
        let scope_txt = if user_scope {
            "current user (~/.local/share/flatpak)"
        } else {
            "system-wide (/var/lib/flatpak, requires PolicyKit authorization)"
        };
        let ctrl = self.clone();
        show_confirm_modal(
            &self.window,
            "Add Flathub Repository",
            &format!(
                "Add the Flathub repository (https://dl.flathub.org/repo/flathub.flatpakrepo) for {scope_txt}?"
            ),
            "Enable Flathub",
            false,
            move || {
                let _ = ctrl.enqueue_mutation(
                    "Configure Flathub Remote".to_string(),
                    BackendKind::Flatpak,
                    BackendMutation::ConfigureFlathub { user_scope },
                );
                ctrl.navigate_to(AppPage::Queue);
            },
        );
    }

    fn apply_and_save_settings(self: &Rc<Self>, cfg: AppSettings) {
        match self
            .settings_store
            .save(&cfg, self.had_corrupt_settings.get())
        {
            Ok(()) => {
                self.had_corrupt_settings.set(false);
                self.search_view
                    .set_show_all_packages(cfg.show_all_packages);
                *self.settings.borrow_mut() = cfg;
                self.reload_backend_data();
                self.show_toast("Settings saved.");
            }
            Err(e) => self.show_toast(&format!("Could not save settings: {e}")),
        }
    }

    fn refresh_remote_catalog(self: &Rc<Self>, url: &str) {
        let trimmed = url.trim();
        if trimmed.is_empty() {
            self.show_toast("Enter an https:// catalog URL first.");
            return;
        }
        if let Err(e) = validate_https_url(trimmed) {
            self.show_toast(&format!("Invalid catalog URL: {e}"));
            return;
        }
        let target_url = trimmed.to_string();
        let cache_dir = self.cache_dir.clone();
        self.show_toast("Refreshing public catalog in background...");

        let (tx, rx) =
            mpsc::channel::<Result<crate::catalog::schema::CatalogDocument, AppCenterError>>();
        thread::spawn(move || {
            let res = fetch_and_cache_public_catalog(&target_url, &cache_dir);
            let _ = tx.send(res);
        });

        let weak = Rc::downgrade(self);
        glib::timeout_add_local(Duration::from_millis(25), move || {
            let Some(ctrl) = weak.upgrade() else {
                return glib::ControlFlow::Break;
            };
            match rx.try_recv() {
                Ok(Ok(doc)) => {
                    ctrl.reload_backend_data();
                    ctrl.show_toast(&format!(
                        "Updated public catalog ({} apps, v{}).",
                        doc.apps.len(),
                        doc.catalog_version
                    ));
                    glib::ControlFlow::Break
                }
                Ok(Err(e)) => {
                    ctrl.show_toast(&format!(
                        "Catalog update failed ({e}); keeping local catalog."
                    ));
                    glib::ControlFlow::Break
                }
                Err(mpsc::TryRecvError::Empty) => glib::ControlFlow::Continue,
                Err(mpsc::TryRecvError::Disconnected) => glib::ControlFlow::Break,
            }
        });
    }

    fn clear_metadata_cache(self: &Rc<Self>) {
        let store = VersionedCacheStore::new(self.cache_dir.clone());
        match store.clear_all() {
            Ok(()) => {
                self.reload_backend_data();
                self.show_toast("Cleared metadata cache and reloaded package state.");
            }
            Err(e) => self.show_toast(&format!("Cache clear failed: {e}")),
        }
    }
}

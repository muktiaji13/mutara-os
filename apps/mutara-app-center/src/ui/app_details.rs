// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::{InstallState, OriginNote};
use crate::search::merger::{AppSourceOption, SourceAvailability, UnifiedAppEntry};
use crate::ui::home::clear_box;
use crate::ui::widgets::{build_app_icon, format_bytes_human, make_badge};
use gtk4::prelude::*;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

pub struct AppDetailsView {
    pub root: gtk4::ScrolledWindow,
    current_entry: Rc<RefCell<Option<UnifiedAppEntry>>>,
    selected_idx: Rc<Cell<usize>>,
    icon_box: gtk4::Box,
    title_lbl: gtk4::Label,
    verified_badge: gtk4::Label,
    summary_lbl: gtk4::Label,
    source_drop: gtk4::DropDown,
    snap_warn_lbl: gtk4::Label,
    launch_btn: gtk4::Button,
    install_btn: gtk4::Button,
    update_btn: gtk4::Button,
    remove_btn: gtk4::Button,
    desc_lbl: gtk4::Label,
    meta_box: gtk4::Box,
}

impl AppDetailsView {
    pub fn new(
        on_back: Rc<dyn Fn()>,
        on_launch: Rc<dyn Fn(UnifiedAppEntry)>,
        on_install: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
        on_remove: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
        on_update: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
    ) -> Self {
        let col = gtk4::Box::new(gtk4::Orientation::Vertical, 14);
        col.set_margin_top(16);
        col.set_margin_bottom(24);
        col.set_margin_start(18);
        col.set_margin_end(18);

        let back_btn = gtk4::Button::with_label("Back");
        back_btn.add_css_class("mc-btn");
        back_btn.set_halign(gtk4::Align::Start);
        back_btn.connect_clicked(move |_| on_back());
        col.append(&back_btn);

        let hero = gtk4::Box::new(gtk4::Orientation::Horizontal, 16);
        hero.add_css_class("mc-card");
        let icon_box = gtk4::Box::new(gtk4::Orientation::Horizontal, 0);
        icon_box.set_valign(gtk4::Align::Center);
        hero.append(&icon_box);

        let hero_info = gtk4::Box::new(gtk4::Orientation::Vertical, 6);
        hero_info.set_hexpand(true);
        let title_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let title_lbl = gtk4::Label::new(Some("Application"));
        title_lbl.add_css_class("mc-page-title");
        title_lbl.set_xalign(0.0);
        title_lbl.set_width_chars(1);
        title_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        title_lbl.set_hexpand(true);
        let verified_badge = make_badge("Verified Metadata", "mc-badge-accent");
        verified_badge.set_visible(false);
        title_row.append(&title_lbl);
        title_row.append(&verified_badge);
        hero_info.append(&title_row);

        let summary_lbl = gtk4::Label::new(Some(""));
        summary_lbl.set_xalign(0.0);
        summary_lbl.set_wrap(true);
        summary_lbl.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        summary_lbl.add_css_class("mc-muted");
        hero_info.append(&summary_lbl);

        let src_ctrl_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let src_lbl = gtk4::Label::new(Some("Source:"));
        src_lbl.add_css_class("mc-muted");
        let source_drop =
            gtk4::DropDown::new(Some(gtk4::StringList::new(&[])), gtk4::Expression::NONE);
        source_drop.set_hexpand(true);
        src_ctrl_row.append(&src_lbl);
        src_ctrl_row.append(&source_drop);
        hero_info.append(&src_ctrl_row);

        let snap_warn_lbl = gtk4::Label::new(Some(
            "Warning: This Ubuntu APT package is a transitional wrapper that requires snapd.",
        ));
        snap_warn_lbl.add_css_class("mc-badge-warn");
        snap_warn_lbl.set_xalign(0.0);
        snap_warn_lbl.set_wrap(true);
        snap_warn_lbl.set_visible(false);
        hero_info.append(&snap_warn_lbl);

        hero.append(&hero_info);

        let action_col = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        action_col.set_valign(gtk4::Align::Center);
        let launch_btn = gtk4::Button::with_label("Launch");
        launch_btn.add_css_class("mc-btn");
        launch_btn.set_visible(false);
        let install_btn = gtk4::Button::with_label("Install");
        install_btn.add_css_class("mc-btn-primary");
        let update_btn = gtk4::Button::with_label("Update");
        update_btn.add_css_class("mc-btn-primary");
        let remove_btn = gtk4::Button::with_label("Remove");
        remove_btn.add_css_class("mc-btn-danger");
        action_col.append(&launch_btn);
        action_col.append(&install_btn);
        action_col.append(&update_btn);
        action_col.append(&remove_btn);
        hero.append(&action_col);
        col.append(&hero);

        let desc_card = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        desc_card.add_css_class("mc-card");
        let desc_hdr = gtk4::Label::new(Some("Overview"));
        desc_hdr.set_xalign(0.0);
        desc_hdr.add_css_class("mc-section-title");
        let desc_lbl = gtk4::Label::new(Some(""));
        desc_lbl.set_xalign(0.0);
        desc_lbl.set_wrap(true);
        desc_lbl.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        desc_lbl.set_selectable(true);
        desc_lbl.add_css_class("mc-muted");
        desc_card.append(&desc_hdr);
        desc_card.append(&desc_lbl);
        col.append(&desc_card);

        let meta_card = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        meta_card.add_css_class("mc-card");
        let meta_hdr = gtk4::Label::new(Some("Package & Source Metadata"));
        meta_hdr.set_xalign(0.0);
        meta_hdr.add_css_class("mc-section-title");
        let meta_box = gtk4::Box::new(gtk4::Orientation::Vertical, 6);
        meta_card.append(&meta_hdr);
        meta_card.append(&meta_box);
        col.append(&meta_card);

        let root = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .propagate_natural_height(false)
            .hexpand(true)
            .vexpand(true)
            .child(&col)
            .build();

        let current_entry: Rc<RefCell<Option<UnifiedAppEntry>>> = Rc::new(RefCell::new(None));
        let selected_idx = Rc::new(Cell::new(0usize));

        let view = Self {
            root,
            current_entry,
            selected_idx,
            icon_box,
            title_lbl,
            verified_badge,
            summary_lbl,
            source_drop,
            snap_warn_lbl,
            launch_btn,
            install_btn,
            update_btn,
            remove_btn,
            desc_lbl,
            meta_box,
        };

        view.wire_signals(on_launch, on_install, on_remove, on_update);
        view
    }

    fn wire_signals(
        &self,
        on_launch: Rc<dyn Fn(UnifiedAppEntry)>,
        on_install: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
        on_remove: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
        on_update: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
    ) {
        {
            let cur = self.current_entry.clone();
            let sel = self.selected_idx.clone();
            let warn_lbl = self.snap_warn_lbl.clone();
            let launch_b = self.launch_btn.clone();
            let inst_b = self.install_btn.clone();
            let upd_b = self.update_btn.clone();
            let rem_b = self.remove_btn.clone();
            let meta_b = self.meta_box.clone();

            self.source_drop.connect_selected_notify(move |drop| {
                let idx = drop.selected() as usize;
                sel.set(idx);
                if let Some(entry) = cur.borrow().as_ref() {
                    if let Some(src) = entry.sources.get(idx) {
                        update_source_dependent_widgets(
                            entry, src, &warn_lbl, &launch_b, &inst_b, &upd_b, &rem_b, &meta_b,
                        );
                    }
                }
            });
        }

        {
            let cur = self.current_entry.clone();
            self.launch_btn.connect_clicked(move |_| {
                if let Some(e) = cur.borrow().as_ref().cloned() {
                    on_launch(e);
                }
            });
        }

        {
            let cur = self.current_entry.clone();
            let sel = self.selected_idx.clone();
            self.install_btn.connect_clicked(move |_| {
                let pair = {
                    let guard = cur.borrow();
                    guard
                        .as_ref()
                        .and_then(|e| e.sources.get(sel.get()).cloned().map(|s| (e.clone(), s)))
                };
                if let Some((e, s)) = pair {
                    on_install(e, s);
                }
            });
        }

        {
            let cur = self.current_entry.clone();
            let sel = self.selected_idx.clone();
            self.remove_btn.connect_clicked(move |_| {
                let pair = {
                    let guard = cur.borrow();
                    guard
                        .as_ref()
                        .and_then(|e| e.sources.get(sel.get()).cloned().map(|s| (e.clone(), s)))
                };
                if let Some((e, s)) = pair {
                    on_remove(e, s);
                }
            });
        }

        {
            let cur = self.current_entry.clone();
            let sel = self.selected_idx.clone();
            self.update_btn.connect_clicked(move |_| {
                let pair = {
                    let guard = cur.borrow();
                    guard
                        .as_ref()
                        .and_then(|e| e.sources.get(sel.get()).cloned().map(|s| (e.clone(), s)))
                };
                if let Some((e, s)) = pair {
                    on_update(e, s);
                }
            });
        }
    }

    pub fn display_entry(&self, entry: &UnifiedAppEntry) {
        *self.current_entry.borrow_mut() = Some(entry.clone());
        let def_idx = entry.default_source_idx.unwrap_or(0);
        self.selected_idx.set(def_idx);

        clear_box(&self.icon_box);
        self.icon_box.append(&build_app_icon(
            entry.icon_path.as_deref(),
            entry.icon_name.as_deref(),
            &entry.name,
            56,
        ));
        self.title_lbl.set_text(&entry.name);
        self.verified_badge.set_visible(entry.verified_metadata);
        self.summary_lbl.set_text(&entry.summary);
        self.desc_lbl.set_text(&entry.description);

        let labels: Vec<String> = entry
            .sources
            .iter()
            .map(|s| {
                let pkg_short = if s.package_id.chars().count() > 28 {
                    let prefix: String = s.package_id.chars().take(25).collect();
                    format!("{prefix}...")
                } else {
                    s.package_id.clone()
                };
                let repo_short = if s.repository.chars().count() > 20 {
                    let prefix: String = s.repository.chars().take(17).collect();
                    format!("{prefix}...")
                } else {
                    s.repository.clone()
                };
                format!("{} - {pkg_short} ({repo_short})", s.backend.display_label())
            })
            .collect();
        let str_refs: Vec<&str> = labels.iter().map(String::as_str).collect();
        let model = gtk4::StringList::new(&str_refs);
        self.source_drop.set_model(Some(&model));
        if def_idx < entry.sources.len() {
            self.source_drop.set_selected(def_idx as u32);
        }

        if let Some(src) = entry.sources.get(def_idx) {
            update_source_dependent_widgets(
                entry,
                src,
                &self.snap_warn_lbl,
                &self.launch_btn,
                &self.install_btn,
                &self.update_btn,
                &self.remove_btn,
                &self.meta_box,
            );
        }
    }

    pub fn select_source_index(&self, idx: usize) -> Option<AppSourceOption> {
        let entry = self.current_entry.borrow().clone()?;
        let src = entry.sources.get(idx)?.clone();
        self.selected_idx.set(idx);
        self.source_drop.set_selected(idx as u32);
        Some(src)
    }

    pub fn current_selection(&self) -> Option<(UnifiedAppEntry, AppSourceOption)> {
        let entry = self.current_entry.borrow().clone()?;
        let src = entry.sources.get(self.selected_idx.get())?.clone();
        Some((entry, src))
    }
}

#[allow(clippy::too_many_arguments)]
fn update_source_dependent_widgets(
    entry: &UnifiedAppEntry,
    src: &AppSourceOption,
    warn_lbl: &gtk4::Label,
    launch_btn: &gtk4::Button,
    install_btn: &gtk4::Button,
    update_btn: &gtk4::Button,
    remove_btn: &gtk4::Button,
    meta_box: &gtk4::Box,
) {
    warn_lbl.set_visible(src.origin_note == OriginNote::UbuntuSnapTransition);

    let is_inst = src.install_state.is_installed();
    let has_upd = matches!(src.install_state, InstallState::UpdateAvailable { .. });

    launch_btn.set_visible(is_inst && entry.kind == crate::package::model::PackageKind::DesktopApp);
    install_btn.set_visible(!is_inst);
    install_btn.set_sensitive(src.availability.is_installable());
    match src.availability {
        SourceAvailability::Available => install_btn.set_label("Install"),
        SourceAvailability::RequiresFlathubRemote => install_btn.set_label("Requires Flathub"),
        SourceAvailability::UnavailableInRepositories => {
            install_btn.set_label("Not in Active Repos")
        }
    }

    update_btn.set_visible(has_upd);
    remove_btn.set_visible(is_inst);

    clear_box(meta_box);
    let availability_txt = match src.availability {
        SourceAvailability::Available => "Available in configured repository metadata",
        SourceAvailability::RequiresFlathubRemote => "Flathub remote not configured yet",
        SourceAvailability::UnavailableInRepositories => {
            "Not present in active repositories (refresh APT or enable Mutara APT Repo)"
        }
    };
    let fields = [
        ("Application ID", entry.id.as_str()),
        ("Backend", src.backend.display_label()),
        ("Package ID", src.package_id.as_str()),
        ("Repository", src.repository.as_str()),
        ("Version", src.version.as_str()),
        ("Availability", availability_txt),
        ("License", entry.license.as_deref().unwrap_or("Unknown")),
        ("Developer", entry.developer.as_deref().unwrap_or("Unknown")),
        ("Homepage", entry.homepage.as_deref().unwrap_or("Unknown")),
        (
            "Download Size",
            &format_bytes_human(src.download_size_bytes),
        ),
        (
            "Installed Size",
            &format_bytes_human(src.installed_size_bytes),
        ),
        (
            "Compatibility",
            entry
                .compatibility_notes
                .as_deref()
                .unwrap_or("Standard Linux desktop package"),
        ),
    ];

    for (k, v) in fields {
        let row = gtk4::Box::new(gtk4::Orientation::Horizontal, 12);
        let kl = gtk4::Label::new(Some(&format!("{k}:")));
        kl.set_width_chars(15);
        kl.set_xalign(0.0);
        kl.add_css_class("mc-muted");
        let vl = gtk4::Label::new(Some(v));
        vl.set_xalign(0.0);
        vl.set_width_chars(1);
        vl.set_hexpand(true);
        vl.set_wrap(true);
        vl.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        vl.set_selectable(true);
        row.append(&kl);
        row.append(&vl);
        meta_box.append(&row);
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::{BackendKind, PackageKind};
use crate::search::engine::SearchEngine;
use crate::search::merger::{AppSourceOption, UnifiedAppEntry};
use crate::ui::home::clear_box;
use crate::ui::icons::VectorIcon;
use crate::ui::widgets::{build_app_icon, build_empty_state, make_badge};
use gtk4::prelude::*;
use std::cell::Cell;
use std::rc::Rc;

pub struct InstalledView {
    pub root: gtk4::Box,
    search_entry: gtk4::SearchEntry,
    source_drop: gtk4::DropDown,
    sort_drop: gtk4::DropDown,
    show_system_switch: gtk4::Switch,
    header_lbl: gtk4::Label,
    list_box: gtk4::Box,
    visible_count: Rc<Cell<usize>>,
}

impl InstalledView {
    pub fn new(on_filter_changed: Rc<dyn Fn()>) -> Self {
        let root = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        root.set_margin_top(16);
        root.set_margin_bottom(16);
        root.set_margin_start(18);
        root.set_margin_end(18);

        let bar = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let search_entry = gtk4::SearchEntry::new();
        search_entry.add_css_class("mc-search");
        search_entry.set_hexpand(true);
        search_entry.set_width_chars(1);
        search_entry.set_placeholder_text(Some("Filter installed apps..."));
        bar.append(&search_entry);

        let source_drop = gtk4::DropDown::new(
            Some(gtk4::StringList::new(&[
                "All", "APT", "Mutara", "Flatpak", "Pacman",
            ])),
            gtk4::Expression::NONE,
        );
        bar.append(&source_drop);

        let sort_drop = gtk4::DropDown::new(
            Some(gtk4::StringList::new(&["A-Z", "Backend"])),
            gtk4::Expression::NONE,
        );
        bar.append(&sort_drop);

        let sys_lbl = gtk4::Label::new(Some("CLI & Sys"));
        sys_lbl.add_css_class("mc-muted");
        let show_system_switch = gtk4::Switch::new();
        show_system_switch.set_valign(gtk4::Align::Center);
        bar.append(&sys_lbl);
        bar.append(&show_system_switch);
        root.append(&bar);

        let header_lbl = gtk4::Label::new(Some("Installed Desktop Applications"));
        header_lbl.set_xalign(0.0);
        header_lbl.set_width_chars(1);
        header_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        header_lbl.add_css_class("mc-muted");
        root.append(&header_lbl);

        let list_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        let scroller = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .propagate_natural_height(false)
            .hexpand(true)
            .vexpand(true)
            .child(&list_box)
            .build();
        root.append(&scroller);

        {
            let cb = on_filter_changed.clone();
            search_entry.connect_search_changed(move |_| cb());
        }
        {
            let cb = on_filter_changed.clone();
            source_drop.connect_selected_notify(move |_| cb());
        }
        {
            let cb = on_filter_changed.clone();
            sort_drop.connect_selected_notify(move |_| cb());
        }
        {
            let cb = on_filter_changed;
            show_system_switch.connect_active_notify(move |_| cb());
        }

        Self {
            root,
            search_entry,
            source_drop,
            sort_drop,
            show_system_switch,
            header_lbl,
            list_box,
            visible_count: Rc::new(Cell::new(0)),
        }
    }

    pub fn visible_count(&self) -> usize {
        self.visible_count.get()
    }

    pub fn refresh(
        &self,
        engine: &SearchEngine,
        on_open_details: Rc<dyn Fn(String)>,
        on_launch: Rc<dyn Fn(UnifiedAppEntry)>,
        on_remove: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
    ) -> usize {
        let q = self.search_entry.text().to_ascii_lowercase();
        let bk_filter = match self.source_drop.selected() {
            1 => Some(BackendKind::Apt),
            2 => Some(BackendKind::Mutara),
            3 => Some(BackendKind::Flatpak),
            4 => Some(BackendKind::Pacman),
            _ => None,
        };
        let include_sys = self.show_system_switch.is_active();

        let mut rows: Vec<(UnifiedAppEntry, AppSourceOption)> = Vec::new();
        for entry in engine.entries() {
            if !include_sys && entry.kind != PackageKind::DesktopApp {
                continue;
            }
            if !q.is_empty()
                && !entry.name.to_ascii_lowercase().contains(&q)
                && !entry.id.to_ascii_lowercase().contains(&q)
            {
                continue;
            }
            for src in &entry.sources {
                if !src.install_state.is_installed() {
                    continue;
                }
                if let Some(bk) = bk_filter {
                    if src.backend != bk {
                        continue;
                    }
                }
                rows.push((entry.clone(), src.clone()));
            }
        }

        if self.sort_drop.selected() == 1 {
            rows.sort_by(|a, b| {
                a.1.backend
                    .as_str()
                    .cmp(b.1.backend.as_str())
                    .then_with(|| a.0.name.cmp(&b.0.name))
            });
        } else {
            rows.sort_by(|a, b| a.0.name.cmp(&b.0.name));
        }

        let count = rows.len();
        self.visible_count.set(count);
        self.header_lbl.set_text(&format!(
            "{count} installed application(s) verified locally"
        ));

        clear_box(&self.list_box);
        if rows.is_empty() {
            self.list_box.append(&build_empty_state(
                VectorIcon::EmptyPackage,
                "No Installed Applications Match",
                "CLI tools and libraries are hidden by default. Enable 'CLI & Sys' to view all.",
            ));
            return 0;
        }

        for (entry, src) in rows.into_iter().take(120) {
            let row = gtk4::Box::new(gtk4::Orientation::Horizontal, 12);
            row.add_css_class("mc-card");
            row.set_hexpand(true);
            row.append(&build_app_icon(
                entry.icon_path.as_deref(),
                entry.icon_name.as_deref(),
                &entry.name,
                36,
            ));

            let info = gtk4::Box::new(gtk4::Orientation::Vertical, 4);
            info.set_hexpand(true);
            let title_line = gtk4::Box::new(gtk4::Orientation::Horizontal, 6);
            let nl = gtk4::Label::new(Some(&entry.name));
            nl.set_xalign(0.0);
            nl.set_width_chars(1);
            nl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
            nl.set_hexpand(true);
            nl.add_css_class("mc-card-title");
            title_line.append(&nl);
            title_line.append(&make_badge(src.backend.display_label(), "mc-badge"));
            if let Some(ver) = src.install_state.installed_version() {
                let vb = make_badge(ver, "mc-badge-success");
                vb.set_ellipsize(gtk4::pango::EllipsizeMode::Middle);
                vb.set_max_width_chars(14);
                title_line.append(&vb);
            }
            info.append(&title_line);

            let sub = gtk4::Label::new(Some(&format!("{} - {}", src.package_id, entry.summary)));
            sub.set_xalign(0.0);
            sub.set_width_chars(1);
            sub.set_hexpand(true);
            sub.set_single_line_mode(true);
            sub.set_ellipsize(gtk4::pango::EllipsizeMode::End);
            sub.add_css_class("mc-muted");
            info.append(&sub);
            row.append(&info);

            let btns = gtk4::Box::new(gtk4::Orientation::Horizontal, 6);
            btns.set_valign(gtk4::Align::Center);

            if entry.kind == PackageKind::DesktopApp {
                let open_btn = gtk4::Button::with_label("Launch");
                open_btn.add_css_class("mc-btn");
                let launch_cb = on_launch.clone();
                let entry_launch = entry.clone();
                open_btn.connect_clicked(move |_| launch_cb(entry_launch.clone()));
                btns.append(&open_btn);
            }

            let det_btn = gtk4::Button::with_label("Details");
            det_btn.add_css_class("mc-btn");
            let det_cb = on_open_details.clone();
            let eid = entry.id.clone();
            det_btn.connect_clicked(move |_| det_cb(eid.clone()));
            btns.append(&det_btn);

            let rem_btn = gtk4::Button::with_label("Remove");
            rem_btn.add_css_class("mc-btn-danger");
            let rem_cb = on_remove.clone();
            rem_btn.connect_clicked(move |_| rem_cb(entry.clone(), src.clone()));
            btns.append(&rem_btn);

            row.append(&btns);
            self.list_box.append(&row);
        }

        count
    }
}

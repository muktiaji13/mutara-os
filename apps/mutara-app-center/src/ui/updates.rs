// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::{BackendKind, PackageUpdate};
use crate::ui::home::clear_box;
use crate::ui::icons::VectorIcon;
use crate::ui::widgets::{build_empty_state, make_badge};
use gtk4::prelude::*;
use std::cell::Cell;
use std::rc::Rc;

pub struct UpdatesView {
    pub root: gtk4::Box,
    summary_lbl: gtk4::Label,
    update_all_btn: gtk4::Button,
    list_box: gtk4::Box,
    visible_count: Rc<Cell<usize>>,
}

impl UpdatesView {
    pub fn new(on_refresh_meta: Rc<dyn Fn()>, on_update_all: Rc<dyn Fn()>) -> Self {
        let root = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        root.set_margin_top(16);
        root.set_margin_bottom(16);
        root.set_margin_start(18);
        root.set_margin_end(18);

        let top_bar = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let summary_lbl = gtk4::Label::new(Some("Available Package Updates"));
        summary_lbl.set_hexpand(true);
        summary_lbl.set_xalign(0.0);
        summary_lbl.set_width_chars(1);
        summary_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        summary_lbl.add_css_class("mc-section-title");
        top_bar.append(&summary_lbl);

        let refresh_btn = gtk4::Button::with_label("Check Updates");
        refresh_btn.add_css_class("mc-btn");
        refresh_btn.connect_clicked(move |_| on_refresh_meta());
        top_bar.append(&refresh_btn);

        let update_all_btn = gtk4::Button::with_label("Update All");
        update_all_btn.add_css_class("mc-btn-primary");
        update_all_btn.connect_clicked(move |_| on_update_all());
        top_bar.append(&update_all_btn);
        root.append(&top_bar);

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

        Self {
            root,
            summary_lbl,
            update_all_btn,
            list_box,
            visible_count: Rc::new(Cell::new(0)),
        }
    }

    pub fn visible_count(&self) -> usize {
        self.visible_count.get()
    }

    pub fn refresh(
        &self,
        updates: &[PackageUpdate],
        on_update_one: Rc<dyn Fn(PackageUpdate)>,
    ) -> usize {
        let count = updates.len();
        self.visible_count.set(count);
        self.summary_lbl
            .set_text(&format!("Available Updates ({count})"));
        self.update_all_btn.set_sensitive(count > 0);

        clear_box(&self.list_box);
        if updates.is_empty() {
            self.list_box.append(&build_empty_state(
                VectorIcon::CheckCircle,
                "System & Applications Up to Date",
                "All indexed packages from your active repositories match the latest versions.",
            ));
            return 0;
        }

        for upd in updates.iter().take(150) {
            let card = gtk4::Box::new(gtk4::Orientation::Horizontal, 12);
            card.add_css_class("mc-card");
            card.set_hexpand(true);

            let col = gtk4::Box::new(gtk4::Orientation::Vertical, 4);
            col.set_hexpand(true);

            let top = gtk4::Box::new(gtk4::Orientation::Horizontal, 6);
            let nl = gtk4::Label::new(Some(&upd.display_name));
            nl.set_xalign(0.0);
            nl.set_width_chars(1);
            nl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
            nl.set_hexpand(true);
            nl.add_css_class("mc-card-title");
            top.append(&nl);
            top.append(&make_badge(upd.backend.display_label(), "mc-badge"));
            let repo_badge = make_badge(&upd.repository, "mc-badge-accent");
            repo_badge.set_ellipsize(gtk4::pango::EllipsizeMode::Middle);
            repo_badge.set_max_width_chars(20);
            repo_badge.set_tooltip_text(Some(&upd.repository));
            top.append(&repo_badge);
            col.append(&top);

            let ver_txt = format!(
                "{}: {} -> {}",
                upd.package_id, upd.installed_version, upd.available_version
            );
            let vl = gtk4::Label::new(Some(&ver_txt));
            vl.set_xalign(0.0);
            vl.set_width_chars(1);
            vl.set_hexpand(true);
            vl.set_single_line_mode(true);
            vl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
            vl.add_css_class("mc-muted");
            col.append(&vl);
            card.append(&col);

            let btn_lbl = if upd.backend == BackendKind::Pacman {
                "Sync Upgrade"
            } else {
                "Update"
            };
            let btn = gtk4::Button::with_label(btn_lbl);
            btn.add_css_class("mc-btn-primary");
            btn.set_valign(gtk4::Align::Center);
            let cb = on_update_one.clone();
            let u_clone = upd.clone();
            btn.connect_clicked(move |_| cb(u_clone.clone()));
            card.append(&btn);

            self.list_box.append(&card);
        }
        count
    }
}

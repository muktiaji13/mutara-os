// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::schema::CatalogCategory;
use crate::search::engine::SearchEngine;
use crate::ui::widgets::{build_app_summary_card, CardCallbacks};
use gtk4::prelude::*;
use std::rc::Rc;

pub struct HomeView {
    pub root: gtk4::ScrolledWindow,
    updates_banner: gtk4::Box,
    updates_label: gtk4::Label,
    mutara_box: gtk4::Box,
    recommended_box: gtk4::Box,
    installed_box: gtk4::Box,
}

impl HomeView {
    pub fn new(
        on_pick_category: Rc<dyn Fn(CatalogCategory)>,
        on_open_updates: Rc<dyn Fn()>,
    ) -> Self {
        let content = gtk4::Box::new(gtk4::Orientation::Vertical, 16);
        content.set_margin_top(16);
        content.set_margin_bottom(24);
        content.set_margin_start(18);
        content.set_margin_end(18);

        let updates_banner = gtk4::Box::new(gtk4::Orientation::Horizontal, 12);
        updates_banner.add_css_class("mc-banner");
        updates_banner.set_visible(false);
        let updates_label = gtk4::Label::new(Some("Package updates are available."));
        updates_label.set_hexpand(true);
        updates_label.set_xalign(0.0);
        updates_label.set_width_chars(1);
        updates_label.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        let view_upd_btn = gtk4::Button::with_label("View Updates");
        view_upd_btn.add_css_class("mc-btn-primary");
        view_upd_btn.connect_clicked(move |_| on_open_updates());
        updates_banner.append(&updates_label);
        updates_banner.append(&view_upd_btn);
        content.append(&updates_banner);

        let cat_hdr = gtk4::Label::new(Some("Categories"));
        cat_hdr.set_xalign(0.0);
        cat_hdr.add_css_class("mc-section-title");
        content.append(&cat_hdr);

        let cat_flow = gtk4::FlowBox::new();
        cat_flow.set_selection_mode(gtk4::SelectionMode::None);
        cat_flow.set_min_children_per_line(1);
        cat_flow.set_max_children_per_line(8);
        cat_flow.set_row_spacing(8);
        cat_flow.set_column_spacing(8);
        for cat in CatalogCategory::ALL {
            let btn = gtk4::Button::with_label(cat.label());
            btn.add_css_class("mc-chip-btn");
            let cb = on_pick_category.clone();
            btn.connect_clicked(move |_| cb(cat));
            cat_flow.insert(&btn, -1);
        }
        content.append(&cat_flow);

        let mutara_hdr = gtk4::Label::new(Some("Mutara Ecosystem & Core"));
        mutara_hdr.set_xalign(0.0);
        mutara_hdr.add_css_class("mc-section-title");
        content.append(&mutara_hdr);
        let mutara_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        content.append(&mutara_box);

        let rec_hdr = gtk4::Label::new(Some("Essential Linux Applications"));
        rec_hdr.set_xalign(0.0);
        rec_hdr.add_css_class("mc-section-title");
        content.append(&rec_hdr);
        let recommended_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        content.append(&recommended_box);

        let inst_hdr = gtk4::Label::new(Some("Ready on This System"));
        inst_hdr.set_xalign(0.0);
        inst_hdr.add_css_class("mc-section-title");
        content.append(&inst_hdr);
        let installed_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        content.append(&installed_box);

        let root = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .propagate_natural_height(false)
            .hexpand(true)
            .vexpand(true)
            .child(&content)
            .build();

        Self {
            root,
            updates_banner,
            updates_label,
            mutara_box,
            recommended_box,
            installed_box,
        }
    }

    pub fn refresh(&self, engine: &SearchEngine, updates_count: usize, cbs: &CardCallbacks) {
        if updates_count > 0 {
            self.updates_label.set_text(&format!(
                "{updates_count} package update(s) ready from configured repositories."
            ));
            self.updates_banner.set_visible(true);
        } else {
            self.updates_banner.set_visible(false);
        }

        clear_box(&self.mutara_box);
        for app in engine
            .entries()
            .iter()
            .filter(|e| e.curated && e.categories.contains(&CatalogCategory::MutaraEcosystem))
            .take(8)
        {
            self.mutara_box.append(&build_app_summary_card(app, cbs));
        }

        clear_box(&self.recommended_box);
        for app in engine
            .recommended()
            .into_iter()
            .filter(|a| !a.categories.contains(&CatalogCategory::MutaraEcosystem))
            .take(8)
        {
            self.recommended_box
                .append(&build_app_summary_card(app, cbs));
        }

        clear_box(&self.installed_box);
        let installed: Vec<_> = engine
            .entries()
            .iter()
            .filter(|e| e.is_installed())
            .take(6)
            .collect();
        if installed.is_empty() {
            let empty = gtk4::Label::new(Some("Scanning installed desktop applications..."));
            empty.set_xalign(0.0);
            empty.add_css_class("mc-muted");
            self.installed_box.append(&empty);
        } else {
            for app in installed {
                self.installed_box.append(&build_app_summary_card(app, cbs));
            }
        }
    }
}

pub fn clear_box(container: &gtk4::Box) {
    while let Some(child) = container.first_child() {
        container.remove(&child);
    }
}

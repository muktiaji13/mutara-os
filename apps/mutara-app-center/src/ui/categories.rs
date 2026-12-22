// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::catalog::schema::CatalogCategory;
use crate::search::engine::SearchEngine;
use crate::ui::home::clear_box;
use crate::ui::icons::VectorIcon;
use crate::ui::widgets::{build_app_summary_card, build_empty_state, CardCallbacks};
use gtk4::prelude::*;
use std::cell::Cell;
use std::rc::Rc;

pub struct CategoriesView {
    pub root: gtk4::Box,
    active_category: Rc<Cell<CatalogCategory>>,
    header_label: gtk4::Label,
    chip_buttons: Vec<(CatalogCategory, gtk4::Button)>,
    results_box: gtk4::Box,
}

impl CategoriesView {
    pub fn new(on_category_changed: Rc<dyn Fn(CatalogCategory)>) -> Self {
        let root = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        root.set_margin_top(16);
        root.set_margin_bottom(16);
        root.set_margin_start(18);
        root.set_margin_end(18);

        let chips_flow = gtk4::FlowBox::new();
        chips_flow.set_selection_mode(gtk4::SelectionMode::None);
        chips_flow.set_min_children_per_line(1);
        chips_flow.set_max_children_per_line(8);
        chips_flow.set_row_spacing(6);
        chips_flow.set_column_spacing(6);

        let active_category = Rc::new(Cell::new(CatalogCategory::MutaraEcosystem));
        let mut chip_buttons = Vec::new();
        for cat in CatalogCategory::ALL {
            let btn = gtk4::Button::with_label(cat.label());
            btn.add_css_class("mc-chip-btn");
            let act = active_category.clone();
            let cb = on_category_changed.clone();
            btn.connect_clicked(move |_| {
                act.set(cat);
                cb(cat);
            });
            chips_flow.insert(&btn, -1);
            chip_buttons.push((cat, btn));
        }
        root.append(&chips_flow);

        let header_label = gtk4::Label::new(Some("Mutara Ecosystem"));
        header_label.set_xalign(0.0);
        header_label.set_width_chars(1);
        header_label.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        header_label.add_css_class("mc-section-title");
        root.append(&header_label);

        let results_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        let scroller = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .propagate_natural_height(false)
            .hexpand(true)
            .vexpand(true)
            .child(&results_box)
            .build();
        root.append(&scroller);

        Self {
            root,
            active_category,
            header_label,
            chip_buttons,
            results_box,
        }
    }

    pub fn set_category(&self, cat: CatalogCategory) {
        self.active_category.set(cat);
    }

    pub fn refresh(&self, engine: &SearchEngine, cbs: &CardCallbacks) -> usize {
        let cat = self.active_category.get();
        for (c, btn) in &self.chip_buttons {
            if *c == cat {
                btn.add_css_class("active-chip");
            } else {
                btn.remove_css_class("active-chip");
            }
        }

        let apps = engine.by_category(cat);
        self.header_label
            .set_text(&format!("{} ({} applications)", cat.label(), apps.len()));

        clear_box(&self.results_box);
        if apps.is_empty() {
            self.results_box.append(&build_empty_state(
                VectorIcon::EmptyPackage,
                &format!("No {} Applications Found", cat.label()),
                "No desktop applications in this category are indexed in your active repositories.",
            ));
            return 0;
        }

        for app in apps.iter().take(60) {
            self.results_box.append(&build_app_summary_card(app, cbs));
        }
        apps.len()
    }
}

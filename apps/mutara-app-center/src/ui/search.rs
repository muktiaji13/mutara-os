// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::BackendKind;
use crate::search::engine::{SearchEngine, SearchFilter};
use crate::ui::home::clear_box;
use crate::ui::icons::VectorIcon;
use crate::ui::widgets::{build_app_summary_card, build_empty_state, CardCallbacks};
use gtk4::glib;
use gtk4::prelude::*;
use std::cell::{Cell, RefCell};
use std::rc::Rc;
use std::time::Duration;

const PAGE_CHUNK: usize = 40;

pub struct SearchView {
    pub root: gtk4::Box,
    pub entry: gtk4::SearchEntry,
    source_drop: gtk4::DropDown,
    all_pkgs_switch: gtk4::Switch,
    count_label: gtk4::Label,
    results_box: gtk4::Box,
    load_more_btn: gtk4::Button,
    visible_limit: Rc<Cell<usize>>,
    debounce_source: Rc<RefCell<Option<glib::SourceId>>>,
    last_hit_count: Rc<Cell<usize>>,
}

impl SearchView {
    pub fn new(on_filter_changed: Rc<dyn Fn()>) -> Self {
        let root = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        root.set_margin_top(16);
        root.set_margin_bottom(16);
        root.set_margin_start(18);
        root.set_margin_end(18);

        let controls = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let entry = gtk4::SearchEntry::new();
        entry.add_css_class("mc-search");
        entry.set_hexpand(true);
        entry.set_width_chars(1);
        entry.set_placeholder_text(Some("Search apps, package IDs, or categories..."));
        controls.append(&entry);

        let source_model =
            gtk4::StringList::new(&["All Sources", "APT", "Mutara Official", "Flatpak", "Pacman"]);
        let source_drop = gtk4::DropDown::new(Some(source_model), gtk4::Expression::NONE);
        controls.append(&source_drop);

        let all_lbl = gtk4::Label::new(Some("CLI & Libs"));
        all_lbl.add_css_class("mc-muted");
        let all_pkgs_switch = gtk4::Switch::new();
        all_pkgs_switch.set_valign(gtk4::Align::Center);
        all_pkgs_switch.set_tooltip_text(Some(
            "Include CLI utilities, fonts, drivers, and system libraries",
        ));
        controls.append(&all_lbl);
        controls.append(&all_pkgs_switch);
        root.append(&controls);

        let count_label = gtk4::Label::new(Some("Type a query or browse packages"));
        count_label.set_xalign(0.0);
        count_label.set_width_chars(1);
        count_label.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        count_label.add_css_class("mc-muted");
        root.append(&count_label);

        let results_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        let load_more_btn = gtk4::Button::with_label("Show More Results");
        load_more_btn.add_css_class("mc-btn");
        load_more_btn.set_halign(gtk4::Align::Center);
        load_more_btn.set_visible(false);

        let scroll_inner = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        scroll_inner.append(&results_box);
        scroll_inner.append(&load_more_btn);

        let scroller = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .propagate_natural_height(false)
            .hexpand(true)
            .vexpand(true)
            .child(&scroll_inner)
            .build();
        root.append(&scroller);

        let visible_limit = Rc::new(Cell::new(PAGE_CHUNK));
        let debounce_source: Rc<RefCell<Option<glib::SourceId>>> = Rc::new(RefCell::new(None));
        let last_hit_count = Rc::new(Cell::new(0));

        {
            let deb = debounce_source.clone();
            let lim = visible_limit.clone();
            let cb = on_filter_changed.clone();
            entry.connect_search_changed(move |_| {
                lim.set(PAGE_CHUNK);
                if let Some(old) = deb.borrow_mut().take() {
                    old.remove();
                }
                let deb_inner = deb.clone();
                let cb_inner = cb.clone();
                let id = glib::timeout_add_local_once(Duration::from_millis(140), move || {
                    let _ = deb_inner.borrow_mut().take();
                    cb_inner();
                });
                *deb.borrow_mut() = Some(id);
            });
        }

        {
            let lim = visible_limit.clone();
            let cb = on_filter_changed.clone();
            source_drop.connect_selected_notify(move |_| {
                lim.set(PAGE_CHUNK);
                cb();
            });
        }

        {
            let lim = visible_limit.clone();
            let cb = on_filter_changed.clone();
            all_pkgs_switch.connect_active_notify(move |_| {
                lim.set(PAGE_CHUNK);
                cb();
            });
        }

        {
            let lim = visible_limit.clone();
            let cb = on_filter_changed;
            load_more_btn.connect_clicked(move |_| {
                lim.set(lim.get() + PAGE_CHUNK);
                cb();
            });
        }

        Self {
            root,
            entry,
            source_drop,
            all_pkgs_switch,
            count_label,
            results_box,
            load_more_btn,
            visible_limit,
            debounce_source,
            last_hit_count,
        }
    }

    pub fn set_show_all_packages(&self, val: bool) {
        if self.all_pkgs_switch.is_active() != val {
            self.all_pkgs_switch.set_active(val);
        }
    }

    pub fn set_query_immediate(&self, query: &str) {
        if let Some(old) = self.debounce_source.borrow_mut().take() {
            old.remove();
        }
        self.visible_limit.set(PAGE_CHUNK);
        self.entry.set_text(query);
        if let Some(pending) = self.debounce_source.borrow_mut().take() {
            pending.remove();
        }
    }

    pub fn refresh(&self, engine: &SearchEngine, cbs: &CardCallbacks) -> usize {
        let backend = match self.source_drop.selected() {
            1 => Some(BackendKind::Apt),
            2 => Some(BackendKind::Mutara),
            3 => Some(BackendKind::Flatpak),
            4 => Some(BackendKind::Pacman),
            _ => None,
        };
        let hits = engine.search(&SearchFilter {
            query: self.entry.text().to_string(),
            category: None,
            backend,
            include_all_packages: self.all_pkgs_switch.is_active(),
            installed_only: false,
        });

        let total = hits.len();
        self.last_hit_count.set(total);
        self.count_label
            .set_text(&format!("{total} matching package(s) (local index)"));

        clear_box(&self.results_box);
        if hits.is_empty() {
            self.results_box.append(&build_empty_state(
                VectorIcon::EmptySearch,
                "No Matching Applications",
                "Try broadening your search terms or enabling 'CLI & Libs'.",
            ));
            self.load_more_btn.set_visible(false);
            return 0;
        }

        let limit = self.visible_limit.get();
        for app in hits.iter().take(limit) {
            self.results_box.append(&build_app_summary_card(app, cbs));
        }
        self.load_more_btn.set_visible(total > limit);
        total
    }
}

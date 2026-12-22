// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::config::settings::{AppSettings, SourcePreference};
use crate::package::apt::MUTARA_APT_SOURCE_NAME;
use crate::package::model::{BackendKind, BackendStatus};
use crate::ui::home::clear_box;
use crate::ui::theme::resolve_tokens_css;
use crate::ui::widgets::make_badge;
use gtk4::prelude::*;
use std::rc::Rc;

pub struct SettingsView {
    pub root: gtk4::ScrolledWindow,
    backends_box: gtk4::Box,
    mutara_apt_banner: gtk4::Box,
    flathub_banner: gtk4::Box,
    source_pref_drop: gtk4::DropDown,
    show_all_switch: gtk4::Switch,
    catalog_url_entry: gtk4::Entry,
}

impl SettingsView {
    pub fn new(
        initial: &AppSettings,
        on_save_settings: Rc<dyn Fn(AppSettings)>,
        on_enable_mutara_apt_repo: Rc<dyn Fn()>,
        on_enable_flathub: Rc<dyn Fn(bool)>,
        on_refresh_remote_catalog: Rc<dyn Fn(String)>,
        on_clear_cache: Rc<dyn Fn()>,
    ) -> Self {
        let col = gtk4::Box::new(gtk4::Orientation::Vertical, 14);
        col.set_margin_top(16);
        col.set_margin_bottom(24);
        col.set_margin_start(18);
        col.set_margin_end(18);

        let hdr = gtk4::Label::new(Some("Settings & Repositories"));
        hdr.set_xalign(0.0);
        hdr.add_css_class("mc-page-title");
        col.append(&hdr);

        // Active Package Backends
        let bk_card = gtk4::Box::new(gtk4::Orientation::Vertical, 10);
        bk_card.add_css_class("mc-card");
        let bk_title = gtk4::Label::new(Some("Package Backends"));
        bk_title.set_xalign(0.0);
        bk_title.add_css_class("mc-section-title");
        let backends_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        bk_card.append(&bk_title);
        bk_card.append(&backends_box);

        // Official Mutara APT Repo Setup Banner
        let mutara_apt_banner = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        mutara_apt_banner.add_css_class("mc-banner");
        mutara_apt_banner.set_visible(false);
        let apt_desc = gtk4::Label::new(Some(
            "Mutara Official APT Repository (https://muktiaji13.github.io/mutara-apt-repo) is not configured in /etc/apt/sources.list.d yet. Enable it to install signed .deb updates for Mutara apps.",
        ));
        apt_desc.set_xalign(0.0);
        apt_desc.set_wrap(true);
        apt_desc.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        apt_desc.add_css_class("mc-muted");
        mutara_apt_banner.append(&apt_desc);

        let apt_enable_btn = gtk4::Button::with_label("Enable Mutara APT Repo");
        apt_enable_btn.add_css_class("mc-btn-primary");
        apt_enable_btn.set_halign(gtk4::Align::Start);
        apt_enable_btn.connect_clicked(move |_| on_enable_mutara_apt_repo());
        mutara_apt_banner.append(&apt_enable_btn);
        bk_card.append(&mutara_apt_banner);

        // Optional Flathub Banner
        let flathub_banner = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        flathub_banner.add_css_class("mc-banner");
        flathub_banner.set_visible(false);
        let fh_desc = gtk4::Label::new(Some(
            "Flathub (https://flathub.org) is not configured yet. Enable it only if you want sandboxed Flatpak apps.",
        ));
        fh_desc.set_xalign(0.0);
        fh_desc.set_wrap(true);
        fh_desc.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        fh_desc.add_css_class("mc-muted");
        flathub_banner.append(&fh_desc);

        let fh_btns = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let fh_user_btn = gtk4::Button::with_label("Enable Flathub (User)");
        fh_user_btn.add_css_class("mc-btn-primary");
        let cb_u = on_enable_flathub.clone();
        fh_user_btn.connect_clicked(move |_| cb_u(true));

        let fh_sys_btn = gtk4::Button::with_label("Enable Flathub (System)");
        fh_sys_btn.add_css_class("mc-btn");
        let cb_s = on_enable_flathub;
        fh_sys_btn.connect_clicked(move |_| cb_s(false));
        fh_btns.append(&fh_user_btn);
        fh_btns.append(&fh_sys_btn);
        flathub_banner.append(&fh_btns);
        bk_card.append(&flathub_banner);
        col.append(&bk_card);

        // Store Preferences & Design System Info Card
        let pref_card = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        pref_card.add_css_class("mc-card");
        let pref_title = gtk4::Label::new(Some("Preferences & Design System"));
        pref_title.set_xalign(0.0);
        pref_title.add_css_class("mc-section-title");
        pref_card.append(&pref_title);

        let ds_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let ds_lbl = gtk4::Label::new(Some("Design System Theme:"));
        ds_lbl.set_hexpand(true);
        ds_lbl.set_xalign(0.0);
        ds_lbl.add_css_class("mc-muted");
        let (_, using_system_tokens) = resolve_tokens_css();
        let ds_badge_txt = if using_system_tokens {
            "Mutara Slate Dark (System tokens.css)"
        } else {
            "Mutara Slate Dark (Embedded Fallback)"
        };
        ds_row.append(&ds_lbl);
        ds_row.append(&make_badge(ds_badge_txt, "mc-badge-accent"));
        pref_card.append(&ds_row);

        let src_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let src_lbl = gtk4::Label::new(Some("Default Source Priority:"));
        src_lbl.set_hexpand(true);
        src_lbl.set_xalign(0.0);
        src_lbl.set_width_chars(1);
        src_lbl.set_wrap(true);
        let source_pref_drop = gtk4::DropDown::new(
            Some(gtk4::StringList::new(&[
                "Native APT / Official First",
                "Flatpak First",
            ])),
            gtk4::Expression::NONE,
        );
        source_pref_drop.set_selected(match initial.source_preference {
            SourcePreference::OfficialNativeFirst => 0,
            SourcePreference::FlatpakFirst => 1,
        });
        src_row.append(&src_lbl);
        src_row.append(&source_pref_drop);
        pref_card.append(&src_row);

        let all_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let all_lbl = gtk4::Label::new(Some("Show CLI tools, libraries, and system packages:"));
        all_lbl.set_hexpand(true);
        all_lbl.set_xalign(0.0);
        all_lbl.set_width_chars(1);
        all_lbl.set_wrap(true);
        let show_all_switch = gtk4::Switch::new();
        show_all_switch.set_active(initial.show_all_packages);
        all_row.append(&all_lbl);
        all_row.append(&show_all_switch);
        pref_card.append(&all_row);

        let url_lbl = gtk4::Label::new(Some(
            "Optional Public Static Catalog HTTPS URL (leave empty for offline bundled catalog):",
        ));
        url_lbl.set_xalign(0.0);
        url_lbl.set_width_chars(1);
        url_lbl.set_wrap(true);
        url_lbl.add_css_class("mc-muted");
        pref_card.append(&url_lbl);

        let url_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let catalog_url_entry = gtk4::Entry::new();
        catalog_url_entry.add_css_class("mc-entry");
        catalog_url_entry.set_hexpand(true);
        catalog_url_entry.set_width_chars(1);
        catalog_url_entry.set_placeholder_text(Some(
            "https://raw.githubusercontent.com/<org>/<repo>/main/catalog/apps.json",
        ));
        catalog_url_entry.set_text(&initial.custom_catalog_url);
        let fetch_cat_btn = gtk4::Button::with_label("Fetch");
        fetch_cat_btn.add_css_class("mc-btn");
        let url_entry_for_fetch = catalog_url_entry.clone();
        fetch_cat_btn.connect_clicked(move |_| {
            on_refresh_remote_catalog(url_entry_for_fetch.text().to_string());
        });
        url_row.append(&catalog_url_entry);
        url_row.append(&fetch_cat_btn);
        pref_card.append(&url_row);

        let action_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        action_row.set_halign(gtk4::Align::End);
        let clear_btn = gtk4::Button::with_label("Clear Cache");
        clear_btn.add_css_class("mc-btn");
        clear_btn.connect_clicked(move |_| on_clear_cache());

        let save_btn = gtk4::Button::with_label("Save Settings");
        save_btn.add_css_class("mc-btn-primary");
        {
            let sp = source_pref_drop.clone();
            let sw = show_all_switch.clone();
            let ue = catalog_url_entry.clone();
            save_btn.connect_clicked(move |_| {
                let cfg = AppSettings {
                    schema_version: 1,
                    source_preference: if sp.selected() == 1 {
                        SourcePreference::FlatpakFirst
                    } else {
                        SourcePreference::OfficialNativeFirst
                    },
                    show_all_packages: sw.is_active(),
                    custom_catalog_url: ue.text().trim().to_string(),
                };
                on_save_settings(cfg);
            });
        }
        action_row.append(&clear_btn);
        action_row.append(&save_btn);
        pref_card.append(&action_row);
        col.append(&pref_card);

        let root = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .propagate_natural_height(false)
            .hexpand(true)
            .vexpand(true)
            .child(&col)
            .build();

        Self {
            root,
            backends_box,
            mutara_apt_banner,
            flathub_banner,
            source_pref_drop,
            show_all_switch,
            catalog_url_entry,
        }
    }

    pub fn refresh_backends(&self, statuses: &[BackendStatus]) {
        let _ = (
            &self.source_pref_drop,
            &self.show_all_switch,
            &self.catalog_url_entry,
        );
        clear_box(&self.backends_box);
        let mut mutara_apt_missing = false;
        let mut flathub_missing = false;

        for st in statuses {
            let row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
            let name_lbl = gtk4::Label::new(Some(st.backend.display_label()));
            name_lbl.set_width_chars(14);
            name_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
            name_lbl.set_xalign(0.0);
            row.append(&name_lbl);

            if st.available {
                row.append(&make_badge("Active", "mc-badge-success"));
                let (srcs, full_tooltip) = if st.configured_sources.is_empty() {
                    ("No configured sources".to_string(), None)
                } else if st.configured_sources.len() > 3 {
                    let preview = st.configured_sources[..3].join(", ");
                    let extra = st.configured_sources.len() - 3;
                    (
                        format!("{preview} (+{extra} more)"),
                        Some(format!(
                            "Configured sources:\n{}",
                            st.configured_sources.join("\n")
                        )),
                    )
                } else {
                    (st.configured_sources.join(", "), None)
                };
                let sl = gtk4::Label::new(Some(&srcs));
                sl.set_xalign(0.0);
                sl.set_width_chars(1);
                sl.set_hexpand(true);
                sl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
                if let Some(tip) = full_tooltip {
                    sl.set_tooltip_text(Some(&tip));
                }
                sl.add_css_class("mc-muted");
                row.append(&sl);

                if st.backend == BackendKind::Apt
                    && !st
                        .configured_sources
                        .iter()
                        .any(|s| s == MUTARA_APT_SOURCE_NAME)
                {
                    mutara_apt_missing = true;
                }
                if st.backend == BackendKind::Flatpak
                    && !st.configured_sources.iter().any(|s| s == "flathub")
                {
                    flathub_missing = true;
                }
            } else {
                row.append(&make_badge("Inactive", "mc-badge"));
            }
            self.backends_box.append(&row);
        }

        self.mutara_apt_banner.set_visible(mutara_apt_missing);
        self.flathub_banner.set_visible(flathub_missing);
    }
}

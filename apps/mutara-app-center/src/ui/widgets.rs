// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::model::{BackendKind, InstallState, OriginNote};
use crate::search::merger::{AppSourceOption, UnifiedAppEntry};
use crate::ui::icons::VectorIcon;
use gtk4::pango::EllipsizeMode;
use gtk4::prelude::*;
use std::path::Path;
use std::rc::Rc;

fn icon_lookup_candidates(name: &str) -> [&str; 3] {
    match name {
        "org.mutara.AppCenter" | "mutara-app-center" => [
            "org.mutara.AppCenter",
            "mutara-app-center",
            "system-software-install",
        ],
        "org.mutara.ControlCenter" | "mutara-control-center" => [
            "org.mutara.ControlCenter",
            "mutara-control-center",
            "preferences-system",
        ],
        "org.mutara.Remote" | "mutara-remote" => [
            "org.mutara.Remote",
            "mutara-remote",
            "preferences-desktop-remote-desktop",
        ],
        "org.mutara.FileManager" | "mutara-files" => [
            "org.mutara.FileManager",
            "mutara-files",
            "system-file-manager",
        ],
        "org.mutara.Pterodactyl" | "mutara-pterodactyl" => [
            "org.mutara.Pterodactyl",
            "mutara-pterodactyl",
            "utilities-terminal",
        ],
        "org.kde.dolphin" => ["org.kde.dolphin", "system-file-manager", "folder"],
        other => [other, "", ""],
    }
}

pub fn build_app_icon(
    icon_path: Option<&str>,
    icon_name: Option<&str>,
    display_name: &str,
    pixel_size: i32,
) -> gtk4::Widget {
    if let Some(p) = icon_path {
        let path = Path::new(p);
        if path.is_file() {
            let img = gtk4::Image::from_file(path);
            img.set_pixel_size(pixel_size);
            img.set_hexpand(false);
            img.set_halign(gtk4::Align::Start);
            img.set_valign(gtk4::Align::Center);
            return img.upcast();
        }
    }
    if let (Some(disp), Some(name)) = (gtk4::gdk::Display::default(), icon_name) {
        let theme = gtk4::IconTheme::for_display(&disp);
        for cand in icon_lookup_candidates(name) {
            if !cand.is_empty() && theme.has_icon(cand) {
                let img = gtk4::Image::from_icon_name(cand);
                img.set_pixel_size(pixel_size);
                img.set_hexpand(false);
                img.set_halign(gtk4::Align::Start);
                img.set_valign(gtk4::Align::Center);
                return img.upcast();
            }
        }
    }
    if matches!(
        icon_name,
        Some("org.mutara.AppCenter" | "mutara-app-center")
    ) {
        let logo = VectorIcon::BrandLogo.widget(pixel_size, (0.945, 0.961, 0.976, 1.0));
        logo.set_halign(gtk4::Align::Start);
        logo.set_valign(gtk4::Align::Center);
        return logo.upcast();
    }

    let tile = gtk4::Box::new(gtk4::Orientation::Vertical, 0);
    tile.add_css_class("mc-monogram-tile");
    tile.set_size_request(pixel_size, pixel_size);
    tile.set_hexpand(false);
    tile.set_valign(gtk4::Align::Center);
    tile.set_halign(gtk4::Align::Start);

    let initial = display_name
        .chars()
        .find(|c| c.is_ascii_alphanumeric())
        .map(|c| c.to_ascii_uppercase().to_string())
        .unwrap_or_else(|| "M".to_string());
    let lbl = gtk4::Label::new(Some(&initial));
    lbl.add_css_class("mc-monogram-letter");
    lbl.set_vexpand(true);
    lbl.set_halign(gtk4::Align::Center);
    lbl.set_valign(gtk4::Align::Center);
    tile.append(&lbl);
    tile.upcast()
}

pub fn make_badge(text: &str, css_class: &str) -> gtk4::Label {
    let lbl = gtk4::Label::new(Some(text));
    lbl.add_css_class(css_class);
    lbl.set_valign(gtk4::Align::Center);
    lbl
}

pub fn build_empty_state(icon: VectorIcon, title: &str, description: &str) -> gtk4::Box {
    let card = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
    card.add_css_class("mc-empty-card");
    card.set_halign(gtk4::Align::Fill);
    card.set_valign(gtk4::Align::Start);

    let glyph = icon.widget(32, (0.580, 0.639, 0.722, 1.0)); // #94A3B8
    card.append(&glyph);

    let t = gtk4::Label::new(Some(title));
    t.add_css_class("mc-section-title");
    t.set_halign(gtk4::Align::Center);
    t.set_wrap(true);
    t.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
    t.set_justify(gtk4::Justification::Center);
    card.append(&t);

    let d = gtk4::Label::new(Some(description));
    d.add_css_class("mc-muted");
    d.set_halign(gtk4::Align::Center);
    d.set_wrap(true);
    d.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
    d.set_justify(gtk4::Justification::Center);
    card.append(&d);

    card
}

pub fn format_bytes_human(bytes: Option<u64>) -> String {
    let Some(b) = bytes else {
        return "Unknown".to_string();
    };
    if b >= 1_073_741_824 {
        format!("{:.2} GiB", (b as f64) / 1_073_741_824.0)
    } else if b >= 1_048_576 {
        format!("{:.1} MiB", (b as f64) / 1_048_576.0)
    } else if b >= 1024 {
        format!("{:.1} KiB", (b as f64) / 1024.0)
    } else {
        format!("{b} B")
    }
}

#[derive(Clone)]
pub struct CardCallbacks {
    pub on_open_details: Rc<dyn Fn(String)>,
    pub on_quick_install: Rc<dyn Fn(UnifiedAppEntry, AppSourceOption)>,
    pub on_quick_launch: Rc<dyn Fn(UnifiedAppEntry)>,
}

pub fn build_app_summary_card(entry: &UnifiedAppEntry, cbs: &CardCallbacks) -> gtk4::Box {
    let card = gtk4::Box::new(gtk4::Orientation::Horizontal, 12);
    card.add_css_class("mc-card");
    card.set_hexpand(true);

    let icon = build_app_icon(
        entry.icon_path.as_deref(),
        entry.icon_name.as_deref(),
        &entry.name,
        40,
    );
    card.append(&icon);

    let text_col = gtk4::Box::new(gtk4::Orientation::Vertical, 4);
    text_col.set_hexpand(true);

    let title_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 6);
    let name_lbl = gtk4::Label::new(Some(&entry.name));
    name_lbl.set_xalign(0.0);
    name_lbl.set_ellipsize(EllipsizeMode::End);
    name_lbl.set_width_chars(1);
    name_lbl.set_hexpand(true);
    name_lbl.add_css_class("mc-card-title");
    title_row.append(&name_lbl);

    if entry.developer.as_deref() == Some("MutaraOS") {
        title_row.append(&make_badge("Mutara", "mc-badge-accent"));
    } else if entry.verified_metadata {
        title_row.append(&make_badge("Verified", "mc-badge-accent"));
    }
    if entry.has_update() {
        title_row.append(&make_badge("Update", "mc-badge-warn"));
    } else if entry.is_installed() {
        title_row.append(&make_badge("Installed", "mc-badge-success"));
    }
    text_col.append(&title_row);

    let sum_lbl = gtk4::Label::new(Some(&entry.summary));
    sum_lbl.set_xalign(0.0);
    sum_lbl.set_ellipsize(EllipsizeMode::End);
    sum_lbl.set_width_chars(1);
    sum_lbl.set_single_line_mode(true);
    sum_lbl.set_hexpand(true);
    sum_lbl.add_css_class("mc-muted");
    text_col.append(&sum_lbl);

    let src_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 6);
    for src in entry.sources.iter().take(2) {
        let label = if src.origin_note == OriginNote::UbuntuSnapTransition {
            format!("{} (Snap Wrapper)", src.backend.display_label())
        } else {
            src.backend.display_label().to_string()
        };
        let cls = if src.origin_note == OriginNote::UbuntuSnapTransition {
            "mc-badge-warn"
        } else {
            "mc-badge"
        };
        src_row.append(&make_badge(&label, cls));
    }
    if let Some(def) = entry.default_source() {
        if def.version != "Unknown" {
            let v_lbl = gtk4::Label::new(Some(&format!("v{}", def.version)));
            v_lbl.add_css_class("mc-meta");
            v_lbl.set_ellipsize(EllipsizeMode::End);
            v_lbl.set_width_chars(1);
            v_lbl.set_max_width_chars(16);
            src_row.append(&v_lbl);
        }
    }
    text_col.append(&src_row);
    card.append(&text_col);

    let actions = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
    actions.set_valign(gtk4::Align::Center);

    if entry.is_installed() {
        let installed_desktop = entry.kind == crate::package::model::PackageKind::DesktopApp
            && entry.sources.iter().any(|s| {
                matches!(
                    s.backend,
                    BackendKind::Apt
                        | BackendKind::Mutara
                        | BackendKind::Flatpak
                        | BackendKind::Pacman
                ) && matches!(
                    s.install_state,
                    InstallState::Installed { .. } | InstallState::UpdateAvailable { .. }
                )
            });
        if installed_desktop {
            let launch_btn = gtk4::Button::with_label("Launch");
            launch_btn.add_css_class("mc-btn");
            let e_clone = entry.clone();
            let l_cb = cbs.on_quick_launch.clone();
            launch_btn.connect_clicked(move |_| l_cb(e_clone.clone()));
            actions.append(&launch_btn);
        }
    } else if let Some(best_src) = entry.best_installable_source() {
        let inst_btn = gtk4::Button::with_label("Install");
        inst_btn.add_css_class("mc-btn-primary");
        let e_clone = entry.clone();
        let s_clone = best_src.clone();
        let i_cb = cbs.on_quick_install.clone();
        inst_btn.connect_clicked(move |_| i_cb(e_clone.clone(), s_clone.clone()));
        actions.append(&inst_btn);
    }

    let open_btn = gtk4::Button::with_label("Details");
    open_btn.add_css_class("mc-btn");
    let app_id = entry.id.clone();
    let d_cb = cbs.on_open_details.clone();
    open_btn.connect_clicked(move |_| d_cb(app_id.clone()));
    actions.append(&open_btn);

    card.append(&actions);
    card
}

pub fn show_confirm_modal(
    parent: &impl IsA<gtk4::Window>,
    heading: &str,
    body: &str,
    confirm_label: &str,
    destructive: bool,
    on_confirm: impl Fn() + 'static,
) {
    let dlg = gtk4::Window::builder()
        .transient_for(parent)
        .modal(true)
        .title(heading)
        .default_width(440)
        .resizable(false)
        .build();
    dlg.add_css_class("mutara-appcenter-window");

    let root = gtk4::Box::new(gtk4::Orientation::Vertical, 14);
    root.set_margin_top(18);
    root.set_margin_bottom(18);
    root.set_margin_start(18);
    root.set_margin_end(18);

    let title_lbl = gtk4::Label::new(Some(heading));
    title_lbl.set_xalign(0.0);
    title_lbl.set_wrap(true);
    title_lbl.add_css_class("mc-section-title");
    root.append(&title_lbl);

    let body_lbl = gtk4::Label::new(Some(body));
    body_lbl.set_xalign(0.0);
    body_lbl.set_wrap(true);
    body_lbl.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
    body_lbl.set_selectable(true);
    body_lbl.add_css_class("mc-muted");

    let body_scroll = gtk4::ScrolledWindow::builder()
        .hscrollbar_policy(gtk4::PolicyType::Never)
        .vscrollbar_policy(gtk4::PolicyType::Automatic)
        .propagate_natural_height(true)
        .max_content_height(340)
        .child(&body_lbl)
        .build();
    root.append(&body_scroll);

    let btn_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
    btn_row.set_halign(gtk4::Align::End);

    let cancel_btn = gtk4::Button::with_label("Cancel");
    cancel_btn.add_css_class("mc-btn");
    let dlg_cancel = dlg.clone();
    cancel_btn.connect_clicked(move |_| dlg_cancel.close());

    let ok_btn = gtk4::Button::with_label(confirm_label);
    if destructive {
        ok_btn.add_css_class("mc-btn-danger");
    } else {
        ok_btn.add_css_class("mc-btn-primary");
    }
    let dlg_ok = dlg.clone();
    ok_btn.connect_clicked(move |_| {
        on_confirm();
        dlg_ok.close();
    });

    btn_row.append(&cancel_btn);
    btn_row.append(&ok_btn);
    root.append(&btn_row);

    dlg.set_child(Some(&root));
    dlg.present();
}

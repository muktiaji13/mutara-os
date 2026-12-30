use std::cell::{Cell, RefCell};
use std::path::Path;
use std::process::Command;
use std::rc::Rc;
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::Duration;

use gtk4::gdk;
use gtk4::glib;
use gtk4::prelude::*;
use gtk4::{
    Align, Application, ApplicationWindow, Box as GtkBox, Button, CssProvider, HeaderBar,
    IconTheme, Image, Label, Orientation, PolicyType, ScrolledWindow, TextBuffer, TextView,
    WrapMode, STYLE_PROVIDER_PRIORITY_USER,
};

use crate::logs::{read_diagnostic_log, LogTab};
use crate::services::{
    collect_live_snapshot, format_megabytes, run_helper_action, ActionOutcome, HelperAction,
    StackSnapshot, UnitReading, PANEL_UNITS, WINGS_UNITS,
};

const CENTRAL_MUTARA_CSS_PATH: &str = "/usr/share/mutara/design-system/mutara-gtk4.css";
const APP_CSS: &str = include_str!("../assets/app.css");
const PANEL_URL: &str = "http://localhost:8000";

const FALLBACK_MUTARA_TOKENS_CSS: &str = r#"
@define-color bg_primary #0B0F19;
@define-color bg_surface #111827;
@define-color bg_elevated #182235;
@define-color bg_hover #1E293B;
@define-color bg_active #243247;
@define-color accent_primary #2563EB;
@define-color accent_primary_hover #3B82F6;
@define-color accent_primary_active #1D4ED8;
@define-color accent_subtle alpha(@accent_primary, 0.18);
@define-color accent_secondary #06B6D4;
@define-color fg_primary #F1F5F9;
@define-color fg_secondary #94A3B8;
@define-color fg_disabled #64748B;
@define-color fg_on_accent #F8FAFC;
@define-color border_subtle #1E293B;
@define-color border_control #334155;
@define-color border_focus #3B82F6;
@define-color danger_color #DC2626;
@define-color danger_hover #EF4444;
@define-color success_color #10B981;
@define-color warning_color #D97706;
"#;

pub fn load_and_validate_css(register_on_display: bool) -> Result<(), Vec<String>> {
    load_and_validate_css_from_path(Path::new(CENTRAL_MUTARA_CSS_PATH), register_on_display)
        .map(|_| ())
}

pub fn compose_stylesheet_from_path(central_css_path: &Path) -> String {
    let disk_css = std::fs::read_to_string(central_css_path).unwrap_or_default();
    let base_css = if disk_css.trim().is_empty() {
        FALLBACK_MUTARA_TOKENS_CSS
    } else {
        disk_css.as_str()
    };
    format!("{base_css}\n\n{APP_CSS}")
}

pub fn load_and_validate_css_from_path(
    central_css_path: &Path,
    register_on_display: bool,
) -> Result<CssProvider, Vec<String>> {
    let combined = compose_stylesheet_from_path(central_css_path);

    let errors: Rc<RefCell<Vec<String>>> = Rc::new(RefCell::new(Vec::new()));
    let provider = CssProvider::new();
    let err_clone = Rc::clone(&errors);
    provider.connect_parsing_error(move |_prov, section, err| {
        let line = section.start_location().lines() + 1;
        err_clone
            .borrow_mut()
            .push(format!("line {}: {}", line, err));
    });

    provider.load_from_data(&combined);

    let collected = errors.borrow().clone();
    if !collected.is_empty() {
        return Err(collected);
    }

    if register_on_display {
        if let Some(display) = gdk::Display::default() {
            gtk4::style_context_add_provider_for_display(
                &display,
                &provider,
                STYLE_PROVIDER_PRIORITY_USER + 1,
            );
        }
    }
    Ok(provider)
}

fn register_icon_paths() {
    if let Some(display) = gdk::Display::default() {
        let theme = IconTheme::for_display(&display);
        for candidate in [
            "/usr/share/icons/Mutara-Icons/scalable/actions",
            "/usr/share/icons/Mutara-Icons/scalable/apps",
            "assets/icons/actions",
            "assets/icons",
        ] {
            let p = Path::new(candidate);
            if p.is_dir() {
                theme.add_search_path(p);
            }
        }
    }
}

fn make_icon_button(icon_name: &str, text: &str, classes: &[&str]) -> Button {
    let btn = Button::new();
    for cls in classes {
        btn.add_css_class(cls);
    }
    let row = GtkBox::new(Orientation::Horizontal, 8);
    row.set_halign(Align::Center);
    row.set_valign(Align::Center);

    let img = Image::from_icon_name(icon_name);
    img.set_pixel_size(16);
    img.set_valign(Align::Center);

    let lbl = Label::new(Some(text));
    lbl.set_valign(Align::Center);

    row.append(&img);
    row.append(&lbl);
    btn.set_child(Some(&row));
    btn
}

struct UnitRowWidgets {
    dot: GtkBox,
    state_and_ram: Label,
}

fn build_unit_row(label_text: &str) -> (GtkBox, UnitRowWidgets) {
    let row = GtkBox::new(Orientation::Horizontal, 10);
    row.add_css_class("ptero-unit-row");
    row.set_valign(Align::Center);

    let dot = GtkBox::new(Orientation::Horizontal, 0);
    dot.add_css_class("ptero-dot-stopped");
    dot.set_valign(Align::Center);

    let name_lbl = Label::new(Some(label_text));
    name_lbl.add_css_class("ptero-unit-name");
    name_lbl.set_halign(Align::Start);
    name_lbl.set_hexpand(true);
    name_lbl.set_valign(Align::Center);

    let info_lbl = Label::new(Some("Stopped"));
    info_lbl.add_css_class("ptero-unit-ram");
    info_lbl.set_halign(Align::End);
    info_lbl.set_valign(Align::Center);

    row.append(&dot);
    row.append(&name_lbl);
    row.append(&info_lbl);

    (
        row,
        UnitRowWidgets {
            dot,
            state_and_ram: info_lbl,
        },
    )
}

fn set_pill_style(lbl: &Label, text: &str, mode: &str) {
    lbl.set_text(text);
    lbl.remove_css_class("ptero-pill-online");
    lbl.remove_css_class("ptero-pill-offline");
    lbl.remove_css_class("ptero-pill-busy");
    match mode {
        "online" => lbl.add_css_class("ptero-pill-online"),
        "busy" => lbl.add_css_class("ptero-pill-busy"),
        _ => lbl.add_css_class("ptero-pill-offline"),
    }
}

fn update_unit_rows(widgets: &[UnitRowWidgets], readings: &[UnitReading]) {
    for (w, r) in widgets.iter().zip(readings.iter()) {
        w.dot.remove_css_class("ptero-dot-active");
        w.dot.remove_css_class("ptero-dot-stopped");
        if r.active {
            w.dot.add_css_class("ptero-dot-active");
            if r.memory_bytes > 0 {
                w.state_and_ram
                    .set_text(&format!("Active · {}", format_megabytes(r.memory_bytes)));
            } else {
                w.state_and_ram.set_text("Active");
            }
        } else {
            w.dot.add_css_class("ptero-dot-stopped");
            w.state_and_ram.set_text(&r.state_text);
        }
    }
}

struct UiState {
    busy: Cell<bool>,
    current_tab: Cell<LogTab>,
    activity_log: RefCell<String>,
    header_pill: Label,
    total_ram_lbl: Label,
    open_panel_btn: Button,
    start_all_btn: Button,
    stop_all_btn: Button,
    panel_pill: Label,
    panel_ram_lbl: Label,
    panel_rows: Vec<UnitRowWidgets>,
    panel_start_btn: Button,
    panel_stop_btn: Button,
    panel_restart_btn: Button,
    wings_pill: Label,
    wings_ram_lbl: Label,
    wings_rows: Vec<UnitRowWidgets>,
    wings_start_btn: Button,
    wings_stop_btn: Button,
    wings_restart_btn: Button,
    tab_buttons: Vec<(LogTab, Button)>,
    log_buffer: TextBuffer,
}

impl UiState {
    fn append_activity(&self, line: &str) {
        {
            let mut log = self.activity_log.borrow_mut();
            if !log.is_empty() && !log.ends_with('\n') {
                log.push('\n');
            }
            log.push_str(line.trim_end());
            log.push('\n');
        }
        if self.current_tab.get() == LogTab::Activity {
            self.log_buffer.set_text(&self.activity_log.borrow());
        }
    }

    fn refresh_log_view(&self) {
        let tab = self.current_tab.get();
        for (t, b) in &self.tab_buttons {
            if *t == tab {
                b.add_css_class("ptero-tab-btn-active");
            } else {
                b.remove_css_class("ptero-tab-btn-active");
            }
        }
        if tab == LogTab::Activity {
            self.log_buffer.set_text(&self.activity_log.borrow());
        } else {
            let txt = read_diagnostic_log(tab);
            self.log_buffer.set_text(&txt);
        }
    }

    fn apply_snapshot(&self, snap: &StackSnapshot) {
        let is_busy = self.busy.get();
        let total_ram = format_megabytes(snap.total_ram_bytes());
        self.total_ram_lbl.set_text(&total_ram);

        update_unit_rows(&self.panel_rows, &snap.panel_units);
        update_unit_rows(&self.wings_rows, &snap.wings_units);

        self.panel_ram_lbl
            .set_text(&format_megabytes(snap.panel_ram_bytes));
        self.wings_ram_lbl
            .set_text(&format_megabytes(snap.wings_ram_bytes));

        let panel_any = snap.panel_units.iter().any(|u| u.active);
        let wings_any = snap.wings_units.iter().any(|u| u.active);

        if is_busy {
            set_pill_style(&self.header_pill, "Working...", "busy");
        } else if snap.panel_online && snap.wings_online {
            set_pill_style(
                &self.header_pill,
                &format!("Full Stack Online · {}", total_ram),
                "online",
            );
        } else if snap.panel_online {
            set_pill_style(
                &self.header_pill,
                &format!("Panel Online · {}", total_ram),
                "online",
            );
        } else if panel_any || wings_any {
            set_pill_style(&self.header_pill, "Partial Active", "busy");
        } else {
            set_pill_style(&self.header_pill, "All Stopped · 0.0 MB", "offline");
        }

        if snap.panel_online {
            set_pill_style(&self.panel_pill, "Online", "online");
        } else if panel_any {
            set_pill_style(&self.panel_pill, "Partial", "busy");
        } else {
            set_pill_style(&self.panel_pill, "Stopped", "offline");
        }

        if snap.wings_online {
            set_pill_style(&self.wings_pill, "Online", "online");
        } else if wings_any {
            set_pill_style(&self.wings_pill, "Partial", "busy");
        } else {
            set_pill_style(&self.wings_pill, "Stopped", "offline");
        }

        self.open_panel_btn.set_sensitive(snap.panel_online);

        self.start_all_btn
            .set_sensitive(!is_busy && !(snap.panel_online && snap.wings_online));
        self.stop_all_btn
            .set_sensitive(!is_busy && (panel_any || wings_any));

        self.panel_start_btn
            .set_sensitive(!is_busy && !snap.panel_online);
        self.panel_stop_btn.set_sensitive(!is_busy && panel_any);
        self.panel_restart_btn.set_sensitive(!is_busy && panel_any);

        self.wings_start_btn
            .set_sensitive(!is_busy && !snap.wings_online);
        self.wings_stop_btn.set_sensitive(!is_busy && wings_any);
        self.wings_restart_btn.set_sensitive(!is_busy && wings_any);
    }
}

fn dispatch_action(state: &Rc<UiState>, action: HelperAction) {
    if state.busy.get() {
        return;
    }
    state.busy.set(true);
    state.current_tab.set(LogTab::Activity);
    state.refresh_log_view();
    state.append_activity(&format!(">> {}...", action.display_title()));
    state.apply_snapshot(&collect_live_snapshot());

    let slot: Arc<Mutex<Option<ActionOutcome>>> = Arc::new(Mutex::new(None));
    let slot_worker = Arc::clone(&slot);

    thread::spawn(move || {
        let outcome = run_helper_action(action);
        if let Ok(mut guard) = slot_worker.lock() {
            *guard = Some(outcome);
        }
    });

    let state_poll = Rc::clone(state);
    glib::timeout_add_local(Duration::from_millis(120), move || {
        let maybe_done = slot.lock().ok().and_then(|mut g| g.take());
        if let Some(outcome) = maybe_done {
            state_poll.busy.set(false);
            match outcome {
                ActionOutcome::Succeeded(out) => {
                    if !out.trim().is_empty() {
                        state_poll.append_activity(&out);
                    }
                    state_poll
                        .append_activity(&format!("[OK] {} completed.", action.display_title()));
                }
                ActionOutcome::Cancelled => {
                    state_poll.append_activity("Authentication cancelled by user.");
                }
                ActionOutcome::Failed { code, output } => {
                    if !output.trim().is_empty() {
                        state_poll.append_activity(&output);
                    }
                    state_poll.append_activity(&format!(
                        "[ERROR] {} exited with code {}.",
                        action.display_title(),
                        code
                    ));
                }
            }
            state_poll.apply_snapshot(&collect_live_snapshot());
            glib::ControlFlow::Break
        } else {
            glib::ControlFlow::Continue
        }
    });
}

pub fn build_ui(app: &Application) {
    let _ = load_and_validate_css(true);
    register_icon_paths();

    let window = ApplicationWindow::builder()
        .application(app)
        .title("Mutara Pterodactyl")
        .default_width(880)
        .default_height(610)
        .width_request(740)
        .height_request(520)
        .build();

    // HeaderBar (suppress duplicate centered title_widget since left brand group displays title + status pill)
    let header = HeaderBar::new();
    header.set_show_title_buttons(true);
    let empty_center = GtkBox::new(Orientation::Horizontal, 0);
    header.set_title_widget(Some(&empty_center));

    let title_box = GtkBox::new(Orientation::Horizontal, 10);
    title_box.set_valign(Align::Center);
    let app_img = Image::from_icon_name("org.mutara.Pterodactyl");
    app_img.set_pixel_size(22);
    let title_lbl = Label::new(Some("Mutara Pterodactyl"));
    title_lbl.add_css_class("ptero-section-title");

    let header_pill = Label::new(Some("All Stopped · 0.0 MB"));
    header_pill.add_css_class("ptero-pill");
    header_pill.add_css_class("ptero-pill-offline");
    header_pill.set_valign(Align::Center);

    title_box.append(&app_img);
    title_box.append(&title_lbl);
    title_box.append(&header_pill);
    header.pack_start(&title_box);

    let hdr_actions = GtkBox::new(Orientation::Horizontal, 8);
    hdr_actions.set_valign(Align::Center);
    let start_all_btn = make_icon_button(
        "mutara-play-symbolic",
        "Start All",
        &["ptero-btn-compact", "suggested-action"],
    );
    let stop_all_btn = make_icon_button(
        "mutara-stop-symbolic",
        "Stop All",
        &["ptero-btn-compact", "destructive-action"],
    );
    hdr_actions.append(&start_all_btn);
    hdr_actions.append(&stop_all_btn);
    header.pack_end(&hdr_actions);
    window.set_titlebar(Some(&header));

    // Root container (strict 24px side margins, 16px top/bottom, 12px section spacing for 1366x768 fit)
    let root = GtkBox::new(Orientation::Vertical, 12);
    root.set_margin_top(12);
    root.set_margin_bottom(12);
    root.set_margin_start(20);
    root.set_margin_end(20);

    // 1. Endpoint & Quick Access Bar
    let endpoint_bar = GtkBox::new(Orientation::Horizontal, 16);
    endpoint_bar.add_css_class("ptero-endpoint-bar");
    endpoint_bar.set_valign(Align::Center);

    let meta_box = GtkBox::new(Orientation::Horizontal, 16);
    meta_box.set_hexpand(true);
    meta_box.set_valign(Align::Center);

    let make_kv = |k: &str, v: &str| -> (GtkBox, Label) {
        let col = GtkBox::new(Orientation::Vertical, 2);
        let kl = Label::new(Some(k));
        kl.add_css_class("ptero-meta-label");
        kl.set_halign(Align::Start);
        let vl = Label::new(Some(v));
        vl.add_css_class("ptero-meta-value");
        vl.set_halign(Align::Start);
        vl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        col.append(&kl);
        col.append(&vl);
        (col, vl)
    };

    let (kv_url, _) = make_kv("PANEL URL", PANEL_URL);
    let (kv_access, _) = make_kv("ACCESS", "127.0.0.1:8000 (Local)");
    let (kv_node, _) = make_kv("WINGS NODE", "localhost:8080 · :2022");
    let (kv_ram, total_ram_lbl) = make_kv("STACK RAM", "0.0 MB");

    meta_box.append(&kv_url);
    meta_box.append(&kv_access);
    meta_box.append(&kv_node);
    meta_box.append(&kv_ram);

    let endpoint_btns = GtkBox::new(Orientation::Horizontal, 8);
    endpoint_btns.set_valign(Align::Center);
    let copy_url_btn = Button::with_label("Copy URL");
    copy_url_btn.add_css_class("ptero-btn");
    let open_panel_btn = make_icon_button(
        "mutara-external-symbolic",
        "Open Panel",
        &["ptero-btn", "suggested-action"],
    );
    endpoint_btns.append(&copy_url_btn);
    endpoint_btns.append(&open_panel_btn);

    endpoint_bar.append(&meta_box);
    endpoint_bar.append(&endpoint_btns);
    root.append(&endpoint_bar);

    // 2. Two Equal-Width Side-by-Side Service Cards
    let cards_row = GtkBox::new(Orientation::Horizontal, 16);
    cards_row.set_homogeneous(true);

    // Card 1: Pterodactyl Web Panel
    let panel_card = GtkBox::new(Orientation::Vertical, 8);
    panel_card.add_css_class("ptero-card");

    let panel_hdr = GtkBox::new(Orientation::Horizontal, 8);
    panel_hdr.set_valign(Align::Center);
    let panel_ico = Image::from_icon_name("mutara-server-symbolic");
    panel_ico.set_pixel_size(18);
    let panel_title = Label::new(Some("Pterodactyl Panel"));
    panel_title.add_css_class("ptero-section-title");
    panel_title.set_halign(Align::Start);
    panel_title.set_hexpand(true);
    let panel_ram_lbl = Label::new(Some("0.0 MB"));
    panel_ram_lbl.add_css_class("ptero-ram-badge");
    let panel_pill = Label::new(Some("Stopped"));
    panel_pill.add_css_class("ptero-pill");
    panel_pill.add_css_class("ptero-pill-offline");
    panel_hdr.append(&panel_ico);
    panel_hdr.append(&panel_title);
    panel_hdr.append(&panel_ram_lbl);
    panel_hdr.append(&panel_pill);

    let panel_sub = Label::new(Some(
        "Web dashboard, MariaDB, Redis & queue worker (runs without Docker)",
    ));
    panel_sub.add_css_class("ptero-subtitle");
    panel_sub.set_halign(Align::Start);
    panel_sub.set_ellipsize(gtk4::pango::EllipsizeMode::End);

    let panel_list = GtkBox::new(Orientation::Vertical, 4);
    panel_list.set_vexpand(true);
    panel_list.set_valign(Align::Start);
    let mut panel_rows = Vec::new();
    for spec in PANEL_UNITS {
        let (rbox, rw) = build_unit_row(spec.label);
        panel_list.append(&rbox);
        panel_rows.push(rw);
    }

    let panel_btns = GtkBox::new(Orientation::Horizontal, 8);
    panel_btns.set_margin_top(4);
    let panel_start_btn = make_icon_button(
        "mutara-play-symbolic",
        "Start Panel",
        &["ptero-btn", "suggested-action"],
    );
    panel_start_btn.set_hexpand(true);
    let panel_stop_btn = make_icon_button(
        "mutara-stop-symbolic",
        "Stop Panel",
        &["ptero-btn", "destructive-action"],
    );
    panel_stop_btn.set_hexpand(true);
    let panel_restart_btn = make_icon_button("mutara-refresh-symbolic", "Restart", &["ptero-btn"]);
    panel_btns.append(&panel_start_btn);
    panel_btns.append(&panel_stop_btn);
    panel_btns.append(&panel_restart_btn);

    panel_card.append(&panel_hdr);
    panel_card.append(&panel_sub);
    panel_card.append(&panel_list);
    panel_card.append(&panel_btns);

    // Card 2: Wings & Docker Node (Independent)
    let wings_card = GtkBox::new(Orientation::Vertical, 8);
    wings_card.add_css_class("ptero-card");

    let wings_hdr = GtkBox::new(Orientation::Horizontal, 8);
    wings_hdr.set_valign(Align::Center);
    let wings_ico = Image::from_icon_name("mutara-container-symbolic");
    wings_ico.set_pixel_size(18);
    let wings_title = Label::new(Some("Wings & Docker Node"));
    wings_title.add_css_class("ptero-section-title");
    wings_title.set_halign(Align::Start);
    wings_title.set_hexpand(true);
    let wings_ram_lbl = Label::new(Some("0.0 MB"));
    wings_ram_lbl.add_css_class("ptero-ram-badge");
    let wings_pill = Label::new(Some("Stopped"));
    wings_pill.add_css_class("ptero-pill");
    wings_pill.add_css_class("ptero-pill-offline");
    wings_hdr.append(&wings_ico);
    wings_hdr.append(&wings_title);
    wings_hdr.append(&wings_ram_lbl);
    wings_hdr.append(&wings_pill);

    let wings_sub = Label::new(Some(
        "Optional container engine for running local game and bot servers",
    ));
    wings_sub.add_css_class("ptero-subtitle");
    wings_sub.set_halign(Align::Start);
    wings_sub.set_ellipsize(gtk4::pango::EllipsizeMode::End);

    let wings_list = GtkBox::new(Orientation::Vertical, 4);
    wings_list.set_vexpand(true);
    wings_list.set_valign(Align::Start);
    let mut wings_rows = Vec::new();
    for spec in WINGS_UNITS {
        let (rbox, rw) = build_unit_row(spec.label);
        wings_list.append(&rbox);
        wings_rows.push(rw);
    }

    let wings_btns = GtkBox::new(Orientation::Horizontal, 8);
    wings_btns.set_margin_top(4);
    let wings_start_btn = make_icon_button(
        "mutara-play-symbolic",
        "Start Wings",
        &["ptero-btn", "suggested-action"],
    );
    wings_start_btn.set_hexpand(true);
    let wings_stop_btn = make_icon_button(
        "mutara-stop-symbolic",
        "Stop Wings",
        &["ptero-btn", "destructive-action"],
    );
    wings_stop_btn.set_hexpand(true);
    let wings_restart_btn = make_icon_button("mutara-refresh-symbolic", "Restart", &["ptero-btn"]);
    wings_btns.append(&wings_start_btn);
    wings_btns.append(&wings_stop_btn);
    wings_btns.append(&wings_restart_btn);

    wings_card.append(&wings_hdr);
    wings_card.append(&wings_sub);
    wings_card.append(&wings_list);
    wings_card.append(&wings_btns);

    cards_row.append(&panel_card);
    cards_row.append(&wings_card);
    root.append(&cards_row);

    // 3. Diagnostics & Activity Console
    let console_card = GtkBox::new(Orientation::Vertical, 10);
    console_card.add_css_class("ptero-card");
    console_card.set_vexpand(true);

    let console_bar = GtkBox::new(Orientation::Horizontal, 6);
    console_bar.set_valign(Align::Center);

    let tab_activity = Button::with_label("Activity");
    tab_activity.add_css_class("ptero-tab-btn");
    tab_activity.add_css_class("ptero-tab-btn-active");
    let tab_panel_log = Button::with_label("Panel Log");
    tab_panel_log.add_css_class("ptero-tab-btn");
    let tab_queue_log = Button::with_label("Queue Log");
    tab_queue_log.add_css_class("ptero-tab-btn");
    let tab_wings_log = Button::with_label("Wings Log");
    tab_wings_log.add_css_class("ptero-tab-btn");

    let tab_spacer = GtkBox::new(Orientation::Horizontal, 0);
    tab_spacer.set_hexpand(true);

    let refresh_btn =
        make_icon_button("mutara-refresh-symbolic", "Refresh", &["ptero-btn-compact"]);

    console_bar.append(&tab_activity);
    console_bar.append(&tab_panel_log);
    console_bar.append(&tab_queue_log);
    console_bar.append(&tab_wings_log);
    console_bar.append(&tab_spacer);
    console_bar.append(&refresh_btn);

    let log_view = TextView::new();
    log_view.set_editable(false);
    log_view.set_cursor_visible(false);
    log_view.set_monospace(true);
    log_view.set_wrap_mode(WrapMode::WordChar);
    log_view.set_top_margin(10);
    log_view.set_bottom_margin(10);
    log_view.set_left_margin(12);
    log_view.set_right_margin(12);
    log_view.add_css_class("ptero-log-view");

    let log_buffer = log_view.buffer();

    let log_scroll = ScrolledWindow::builder()
        .hscrollbar_policy(PolicyType::Automatic)
        .vscrollbar_policy(PolicyType::Automatic)
        .min_content_height(64)
        .vexpand(true)
        .child(&log_view)
        .build();
    log_scroll.add_css_class("ptero-log-scroll");

    console_card.append(&console_bar);
    console_card.append(&log_scroll);
    root.append(&console_card);

    window.set_child(Some(&root));

    let state = Rc::new(UiState {
        busy: Cell::new(false),
        current_tab: Cell::new(LogTab::Activity),
        activity_log: RefCell::new(
            "Mutara Pterodactyl ready. Services are set to on-demand mode (0 MB boot overhead).\n"
                .to_string(),
        ),
        header_pill,
        total_ram_lbl,
        open_panel_btn: open_panel_btn.clone(),
        start_all_btn: start_all_btn.clone(),
        stop_all_btn: stop_all_btn.clone(),
        panel_pill,
        panel_ram_lbl,
        panel_rows,
        panel_start_btn: panel_start_btn.clone(),
        panel_stop_btn: panel_stop_btn.clone(),
        panel_restart_btn: panel_restart_btn.clone(),
        wings_pill,
        wings_ram_lbl,
        wings_rows,
        wings_start_btn: wings_start_btn.clone(),
        wings_stop_btn: wings_stop_btn.clone(),
        wings_restart_btn: wings_restart_btn.clone(),
        tab_buttons: vec![
            (LogTab::Activity, tab_activity.clone()),
            (LogTab::Panel, tab_panel_log.clone()),
            (LogTab::Queue, tab_queue_log.clone()),
            (LogTab::Wings, tab_wings_log.clone()),
        ],
        log_buffer,
    });

    state.refresh_log_view();
    state.apply_snapshot(&collect_live_snapshot());

    // Wire actions
    for (btn, act) in [
        (&start_all_btn, HelperAction::StartAll),
        (&stop_all_btn, HelperAction::StopAll),
        (&panel_start_btn, HelperAction::StartPanel),
        (&panel_stop_btn, HelperAction::StopPanel),
        (&panel_restart_btn, HelperAction::RestartPanel),
        (&wings_start_btn, HelperAction::StartWings),
        (&wings_stop_btn, HelperAction::StopWings),
        (&wings_restart_btn, HelperAction::RestartWings),
    ] {
        let st = Rc::clone(&state);
        btn.connect_clicked(move |_| {
            dispatch_action(&st, act);
        });
    }

    {
        let st = Rc::clone(&state);
        open_panel_btn.connect_clicked(move |_| {
            match Command::new("xdg-open").arg(PANEL_URL).spawn() {
                Ok(_) => st.append_activity("Opened http://localhost:8000 in default browser."),
                Err(e) => st.append_activity(&format!("Failed to launch browser: {}", e)),
            }
        });
    }

    {
        let st = Rc::clone(&state);
        copy_url_btn.connect_clicked(move |_| {
            if let Some(display) = gdk::Display::default() {
                display.clipboard().set_text(PANEL_URL);
                st.append_activity("Copied local Panel URL (http://localhost:8000) to clipboard.");
            }
        });
    }

    for (tab_kind, btn) in [
        (LogTab::Activity, &tab_activity),
        (LogTab::Panel, &tab_panel_log),
        (LogTab::Queue, &tab_queue_log),
        (LogTab::Wings, &tab_wings_log),
    ] {
        let st = Rc::clone(&state);
        btn.connect_clicked(move |_| {
            st.current_tab.set(tab_kind);
            st.refresh_log_view();
        });
    }

    {
        let st = Rc::clone(&state);
        refresh_btn.connect_clicked(move |_| {
            st.apply_snapshot(&collect_live_snapshot());
            st.refresh_log_view();
        });
    }

    // Low-overhead 3000ms status refresh while window is open
    let st_timer = Rc::clone(&state);
    let win_weak = window.downgrade();
    glib::timeout_add_seconds_local(3, move || {
        if win_weak.upgrade().is_none() {
            return glib::ControlFlow::Break;
        }
        if !st_timer.busy.get() {
            st_timer.apply_snapshot(&collect_live_snapshot());
        }
        glib::ControlFlow::Continue
    });

    window.present();
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn css_validation_succeeds_even_when_central_system_stylesheet_is_absent() {
        gtk4::init().expect("gtk4 init");
        let missing = Path::new("/nonexistent/mutara-gtk4.css");
        let composed = compose_stylesheet_from_path(missing);
        for token in [
            "@define-color bg_primary",
            "@define-color bg_surface",
            "@define-color fg_primary",
            "@define-color accent_primary",
            "@define-color success_color",
            "@define-color warning_color",
            "@define-color danger_color",
        ] {
            assert!(
                composed.contains(token),
                "Standalone stylesheet missing embedded fallback '{token}' when central CSS is absent"
            );
        }
        let res = load_and_validate_css_from_path(missing, false);
        assert!(res.is_ok(), "CSS validation failed: {res:?}");
    }
}

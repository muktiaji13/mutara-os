// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::package::operation::{OperationId, OperationSnapshot, OperationStatus, ProgressMode};
use crate::ui::icons::VectorIcon;
use crate::ui::widgets::{build_empty_state, make_badge};
use gtk4::prelude::*;
use std::cell::{Cell, RefCell};
use std::collections::{HashMap, HashSet};
use std::rc::Rc;

type CancelCallbackSlot = Rc<RefCell<Option<Rc<dyn Fn(OperationId)>>>>;

struct QueueRowWidgets {
    card: gtk4::Box,
    status_badge: gtk4::Label,
    cancel_btn: gtk4::Button,
    progress_bar: gtk4::ProgressBar,
    message_lbl: gtk4::Label,
    error_lbl: gtk4::Label,
    log_expander: gtk4::Expander,
    log_buffer: gtk4::TextBuffer,
    last_log_count: usize,
    last_first_line: Option<String>,
    is_active_indeterminate: bool,
}

pub struct QueueView {
    pub root: gtk4::Box,
    header_lbl: gtk4::Label,
    list_box: gtk4::Box,
    empty_page: gtk4::Box,
    showing_empty: Cell<bool>,
    rows: RefCell<HashMap<OperationId, QueueRowWidgets>>,
    cancel_cb_slot: CancelCallbackSlot,
    item_count: Rc<Cell<usize>>,
}

impl QueueView {
    pub fn new() -> Self {
        let root = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        root.set_margin_top(16);
        root.set_margin_bottom(16);
        root.set_margin_start(18);
        root.set_margin_end(18);

        let header_lbl = gtk4::Label::new(Some("Operation Queue"));
        header_lbl.set_xalign(0.0);
        header_lbl.set_width_chars(1);
        header_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        header_lbl.add_css_class("mc-section-title");
        root.append(&header_lbl);

        let list_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        let empty_page = build_empty_state(
            VectorIcon::Queue,
            "Operation Queue Empty",
            "Package installations, local .deb installs, updates, and removals run serially here.",
        );
        list_box.append(&empty_page);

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
            header_lbl,
            list_box,
            empty_page,
            showing_empty: Cell::new(true),
            rows: RefCell::new(HashMap::new()),
            cancel_cb_slot: Rc::new(RefCell::new(None)),
            item_count: Rc::new(Cell::new(0)),
        }
    }

    pub fn item_count(&self) -> usize {
        self.item_count.get()
    }

    pub fn pulse_active_indeterminate(&self) {
        for row in self.rows.borrow().values() {
            if row.is_active_indeterminate {
                row.progress_bar.pulse();
            }
        }
    }

    fn build_row(&self, snap: &OperationSnapshot) -> QueueRowWidgets {
        let card = gtk4::Box::new(gtk4::Orientation::Vertical, 8);
        card.add_css_class("mc-card");
        card.set_hexpand(true);

        let top = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let tl = gtk4::Label::new(Some(&snap.title));
        tl.set_hexpand(true);
        tl.set_xalign(0.0);
        tl.set_width_chars(1);
        tl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        tl.add_css_class("mc-card-title");
        top.append(&tl);
        top.append(&make_badge(snap.backend.display_label(), "mc-badge"));

        let status_badge = make_badge(snap.status.label(), "mc-badge-accent");
        top.append(&status_badge);

        let cancel_btn = gtk4::Button::with_label("Cancel");
        cancel_btn.add_css_class("mc-btn");
        let id = snap.id;
        let slot = self.cancel_cb_slot.clone();
        cancel_btn.connect_clicked(move |_| {
            let cb_opt = slot.borrow().clone();
            if let Some(cb) = cb_opt {
                cb(id);
            }
        });
        top.append(&cancel_btn);
        card.append(&top);

        let progress_bar = gtk4::ProgressBar::new();
        progress_bar.set_pulse_step(0.2);
        card.append(&progress_bar);

        let message_lbl = gtk4::Label::new(Some(&snap.message));
        message_lbl.set_xalign(0.0);
        message_lbl.set_width_chars(1);
        message_lbl.set_wrap(true);
        message_lbl.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        message_lbl.add_css_class("mc-muted");
        card.append(&message_lbl);

        let error_lbl = gtk4::Label::new(None);
        error_lbl.set_xalign(0.0);
        error_lbl.set_width_chars(1);
        error_lbl.set_wrap(true);
        error_lbl.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
        error_lbl.set_selectable(true);
        error_lbl.add_css_class("mc-badge-warn");
        error_lbl.set_visible(false);
        card.append(&error_lbl);

        let log_expander = gtk4::Expander::new(Some("Transaction Output Log"));
        let log_buffer = gtk4::TextBuffer::new(None);
        let log_view = gtk4::TextView::with_buffer(&log_buffer);
        log_view.set_editable(false);
        log_view.set_cursor_visible(false);
        log_view.set_monospace(true);
        log_view.set_wrap_mode(gtk4::WrapMode::WordChar);
        log_view.set_left_margin(6);
        log_view.set_right_margin(6);
        log_view.set_top_margin(4);
        log_view.set_bottom_margin(4);
        log_view.add_css_class("mc-log-view");

        let log_scroll = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .min_content_height(96)
            .max_content_height(190)
            .hexpand(true)
            .child(&log_view)
            .build();
        log_scroll.add_css_class("mc-log-scroller");
        log_expander.set_child(Some(&log_scroll));
        log_expander.set_visible(false);
        card.append(&log_expander);

        QueueRowWidgets {
            card,
            status_badge,
            cancel_btn,
            progress_bar,
            message_lbl,
            error_lbl,
            log_expander,
            log_buffer,
            last_log_count: 0,
            last_first_line: None,
            is_active_indeterminate: false,
        }
    }

    pub fn refresh(&self, snapshots: &[OperationSnapshot], on_cancel: Rc<dyn Fn(OperationId)>) {
        *self.cancel_cb_slot.borrow_mut() = Some(on_cancel);
        self.item_count.set(snapshots.len());
        let active = snapshots.iter().filter(|s| !s.status.is_terminal()).count();
        self.header_lbl.set_text(&format!(
            "Operation Queue ({active} active, {} total)",
            snapshots.len()
        ));

        if snapshots.is_empty() {
            let mut rows = self.rows.borrow_mut();
            for row in rows.values() {
                self.list_box.remove(&row.card);
            }
            rows.clear();
            if !self.showing_empty.get() {
                self.list_box.append(&self.empty_page);
                self.showing_empty.set(true);
            }
            return;
        }

        if self.showing_empty.get() {
            self.list_box.remove(&self.empty_page);
            self.showing_empty.set(false);
        }

        let live_ids: HashSet<OperationId> = snapshots.iter().map(|s| s.id).collect();
        let mut rows = self.rows.borrow_mut();
        let stale_ids: Vec<OperationId> = rows
            .keys()
            .copied()
            .filter(|id| !live_ids.contains(id))
            .collect();
        for sid in stale_ids {
            if let Some(old_row) = rows.remove(&sid) {
                self.list_box.remove(&old_row.card);
            }
        }

        for snap in snapshots {
            rows.entry(snap.id).or_insert_with(|| {
                let row = self.build_row(snap);
                self.list_box.prepend(&row.card);
                row
            });
        }

        for snap in snapshots {
            let Some(row) = rows.get_mut(&snap.id) else {
                continue;
            };
            row.status_badge.set_text(snap.status.label());
            row.status_badge.remove_css_class("mc-badge-success");
            row.status_badge.remove_css_class("mc-badge-warn");
            row.status_badge.remove_css_class("mc-badge-accent");
            let status_cls = match snap.status {
                OperationStatus::Completed => "mc-badge-success",
                OperationStatus::Failed => "mc-badge-warn",
                _ => "mc-badge-accent",
            };
            row.status_badge.add_css_class(status_cls);

            if snap.status.is_terminal() {
                row.cancel_btn.set_visible(false);
            } else {
                row.cancel_btn.set_visible(true);
                row.cancel_btn.set_sensitive(snap.can_cancel);
                if snap.can_cancel {
                    row.cancel_btn.set_tooltip_text(None);
                } else {
                    row.cancel_btn.set_tooltip_text(Some(
                        "Cannot safely interrupt active package database commit.",
                    ));
                }
            }

            match snap.progress {
                ProgressMode::Determinate(pct) => {
                    row.is_active_indeterminate = false;
                    row.progress_bar
                        .set_fraction((f64::from(pct) / 100.0).clamp(0.0, 1.0));
                    row.progress_bar.set_show_text(true);
                    row.progress_bar.set_text(Some(&format!("{pct:.0}%")));
                }
                ProgressMode::Indeterminate => {
                    row.progress_bar.set_show_text(false);
                    row.progress_bar.set_text(None);
                    if snap.status.is_terminal() {
                        row.is_active_indeterminate = false;
                        row.progress_bar.set_fraction(0.0);
                    } else {
                        row.is_active_indeterminate = true;
                        row.progress_bar.pulse();
                    }
                }
            }

            if row.message_lbl.text().as_str() != snap.message {
                row.message_lbl.set_text(&snap.message);
            }

            if let Some(err_txt) = &snap.error {
                let formatted = format!("Error: {err_txt}");
                if row.error_lbl.text().as_str() != formatted {
                    row.error_lbl.set_text(&formatted);
                }
                row.error_lbl.set_visible(true);
            } else {
                row.error_lbl.set_visible(false);
            }

            if snap.log_lines.is_empty() {
                row.log_expander.set_visible(false);
                if row.last_log_count > 0 {
                    row.log_buffer.set_text("");
                }
                row.last_log_count = 0;
                row.last_first_line = None;
            } else {
                row.log_expander.set_visible(true);
                let cur_first = snap.log_lines.first().cloned();
                let ring_rotated = row.last_first_line != cur_first && row.last_log_count > 0;
                if ring_rotated || snap.log_lines.len() < row.last_log_count {
                    row.log_buffer.set_text(&snap.log_lines.join("\n"));
                    row.last_log_count = snap.log_lines.len();
                    row.last_first_line = cur_first;
                } else if snap.log_lines.len() > row.last_log_count {
                    let mut end_iter = row.log_buffer.end_iter();
                    let mut chunk = String::new();
                    if row.last_log_count > 0 {
                        chunk.push('\n');
                    }
                    chunk.push_str(&snap.log_lines[row.last_log_count..].join("\n"));
                    row.log_buffer.insert(&mut end_iter, &chunk);
                    row.last_log_count = snap.log_lines.len();
                    if row.last_first_line.is_none() {
                        row.last_first_line = cur_first;
                    }
                }
            }
        }
    }
}

impl Default for QueueView {
    fn default() -> Self {
        Self::new()
    }
}

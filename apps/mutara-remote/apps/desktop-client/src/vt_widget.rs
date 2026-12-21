// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use gtk4::cairo;
use gtk4::gdk;
use gtk4::glib;
use gtk4::prelude::*;
use remote_core::vt_screen::{VtScreen, ATTR_BOLD, ATTR_INVERSE, ATTR_UNDERLINE, DEFAULT_BG_ARGB};
use std::cell::{Cell, RefCell};
use std::rc::Rc;

const PAD_X: f64 = 8.0;
const PAD_Y: f64 = 8.0;
const FONT_SIZE: f64 = 13.0;
const MAX_SCROLLBACK: usize = 1000;

type InputCb = Rc<RefCell<Option<Box<dyn Fn(&[u8])>>>>;
type ResizeCb = Rc<RefCell<Option<Box<dyn Fn(u16, u16)>>>>;

#[derive(Clone, Copy)]
struct CellMetrics {
    cell_w: f64,
    cell_h: f64,
    ascent: f64,
    measured: bool,
}

impl Default for CellMetrics {
    fn default() -> Self {
        Self {
            cell_w: 8.0,
            cell_h: 17.0,
            ascent: 13.0,
            measured: false,
        }
    }
}

#[inline]
fn argb_to_rgb(argb: u32) -> (f64, f64, f64) {
    let r = f64::from((argb >> 16) & 0xff) / 255.0;
    let g = f64::from((argb >> 8) & 0xff) / 255.0;
    let b = f64::from(argb & 0xff) / 255.0;
    (r, g, b)
}

fn special_key_name(keyval: gdk::Key) -> Option<&'static str> {
    match keyval {
        gdk::Key::Escape => Some("ESC"),
        gdk::Key::Tab | gdk::Key::ISO_Left_Tab => Some("TAB"),
        gdk::Key::Return | gdk::Key::KP_Enter => Some("ENTER"),
        gdk::Key::BackSpace => Some("BS"),
        gdk::Key::Delete | gdk::Key::KP_Delete => Some("DEL"),
        gdk::Key::Up | gdk::Key::KP_Up => Some("UP"),
        gdk::Key::Down | gdk::Key::KP_Down => Some("DOWN"),
        gdk::Key::Right | gdk::Key::KP_Right => Some("RIGHT"),
        gdk::Key::Left | gdk::Key::KP_Left => Some("LEFT"),
        gdk::Key::Home | gdk::Key::KP_Home => Some("HOME"),
        gdk::Key::End | gdk::Key::KP_End => Some("END"),
        gdk::Key::Page_Up | gdk::Key::KP_Page_Up => Some("PGUP"),
        gdk::Key::Page_Down | gdk::Key::KP_Page_Down => Some("PGDN"),
        gdk::Key::F1 => Some("F1"),
        gdk::Key::F2 => Some("F2"),
        gdk::Key::F3 => Some("F3"),
        gdk::Key::F4 => Some("F4"),
        gdk::Key::F5 => Some("F5"),
        gdk::Key::F6 => Some("F6"),
        gdk::Key::F7 => Some("F7"),
        gdk::Key::F8 => Some("F8"),
        gdk::Key::F9 => Some("F9"),
        gdk::Key::F10 => Some("F10"),
        gdk::Key::F11 => Some("F11"),
        gdk::Key::F12 => Some("F12"),
        _ => None,
    }
}

#[derive(Clone)]
pub struct VtTerminalWidget {
    area: gtk4::DrawingArea,
    screen: Rc<RefCell<VtScreen>>,
    scroll_offset: Rc<Cell<usize>>,
    on_input: InputCb,
    on_resize: ResizeCb,
}

impl VtTerminalWidget {
    pub fn new() -> Self {
        let area = gtk4::DrawingArea::new();
        area.set_can_focus(true);
        area.set_focusable(true);
        area.set_hexpand(true);
        area.set_vexpand(true);
        area.set_content_width(640);
        area.set_content_height(380);
        area.add_css_class("mr-terminal-area");

        let screen = Rc::new(RefCell::new(VtScreen::new(80, 24, MAX_SCROLLBACK)));
        let scroll_offset = Rc::new(Cell::new(0usize));
        let metrics = Rc::new(Cell::new(CellMetrics::default()));
        let on_input: InputCb = Rc::new(RefCell::new(None));
        let on_resize: ResizeCb = Rc::new(RefCell::new(None));

        // Cairo renderer
        {
            let scr = Rc::clone(&screen);
            let off_c = Rc::clone(&scroll_offset);
            let met_c = Rc::clone(&metrics);
            area.set_draw_func(move |widget, cr, _w, _h| {
                cr.select_font_face(
                    "JetBrains Mono",
                    cairo::FontSlant::Normal,
                    cairo::FontWeight::Normal,
                );
                cr.set_font_size(FONT_SIZE);

                let mut m = met_c.get();
                if !m.measured {
                    if let (Ok(fe), Ok(te)) = (cr.font_extents(), cr.text_extents("M")) {
                        let cw = te.x_advance().max(7.0);
                        let ch = fe.height().ceil().max(15.0);
                        let asc = fe.ascent().max(11.0);
                        m = CellMetrics {
                            cell_w: cw,
                            cell_h: ch,
                            ascent: asc,
                            measured: true,
                        };
                        met_c.set(m);
                    }
                }

                let (bg_r, bg_g, bg_b) = argb_to_rgb(DEFAULT_BG_ARGB);
                cr.set_source_rgb(bg_r, bg_g, bg_b);
                let _ = cr.paint();

                let scr_ref = scr.borrow();
                let (cols, rows) = scr_ref.dimensions();
                let sb_len = scr_ref.scrollback_len();
                let scroll_off = off_c.get().min(sb_len);
                let (cur_col, cur_row, cur_vis) = scr_ref.cursor_position();
                let has_focus = widget.has_focus();

                let mut ch_buf = [0u8; 4];
                let mut current_bold = false;

                for row_idx in 0..rows {
                    let Some(cells) = scr_ref.visible_row_cells(scroll_off, row_idx) else {
                        continue;
                    };
                    let y_top = PAD_Y + f64::from(row_idx) * m.cell_h;
                    let y_base = y_top + m.ascent;

                    for col_idx in 0..cols {
                        let cell = cells.get(usize::from(col_idx)).copied().unwrap_or_default();
                        let is_cursor =
                            scroll_off == 0 && cur_vis && row_idx == cur_row && col_idx == cur_col;

                        let (mut fg, mut bg) = (cell.fg_argb, cell.bg_argb);
                        if cell.attrs & ATTR_INVERSE != 0 {
                            std::mem::swap(&mut fg, &mut bg);
                        }
                        if is_cursor && has_focus {
                            bg = 0xFF06_B6D4;
                            fg = 0xFF0B_0F19;
                        }

                        let x_left = PAD_X + f64::from(col_idx) * m.cell_w;
                        if bg != DEFAULT_BG_ARGB {
                            let (r, g, b) = argb_to_rgb(bg);
                            cr.set_source_rgb(r, g, b);
                            cr.rectangle(x_left, y_top, m.cell_w + 0.5, m.cell_h);
                            let _ = cr.fill();
                        }

                        if cell.ch != ' ' && cell.ch != '\0' {
                            let want_bold = cell.attrs & ATTR_BOLD != 0;
                            if want_bold != current_bold {
                                current_bold = want_bold;
                                let weight = if want_bold {
                                    cairo::FontWeight::Bold
                                } else {
                                    cairo::FontWeight::Normal
                                };
                                cr.select_font_face(
                                    "JetBrains Mono",
                                    cairo::FontSlant::Normal,
                                    weight,
                                );
                                cr.set_font_size(FONT_SIZE);
                            }
                            let (r, g, b) = argb_to_rgb(fg);
                            cr.set_source_rgb(r, g, b);
                            cr.move_to(x_left, y_base);
                            let s = cell.ch.encode_utf8(&mut ch_buf);
                            let _ = cr.show_text(s);
                        }

                        if cell.attrs & ATTR_UNDERLINE != 0 {
                            let (r, g, b) = argb_to_rgb(fg);
                            cr.set_source_rgb(r, g, b);
                            cr.rectangle(x_left, y_base + 1.5, m.cell_w, 1.0);
                            let _ = cr.fill();
                        }

                        if is_cursor && !has_focus {
                            cr.set_source_rgb(0.024, 0.714, 0.831);
                            cr.set_line_width(1.5);
                            cr.rectangle(
                                x_left + 0.75,
                                y_top + 0.75,
                                m.cell_w - 1.5,
                                m.cell_h - 1.5,
                            );
                            let _ = cr.stroke();
                        }
                    }
                }
            });
        }

        // Dynamic resize -> VtScreen + remote PTY window size callback
        {
            let scr = Rc::clone(&screen);
            let met_c = Rc::clone(&metrics);
            let cb_r = Rc::clone(&on_resize);
            area.connect_resize(move |widget, width, height| {
                let m = met_c.get();
                let usable_w = (f64::from(width) - (PAD_X * 2.0)).max(m.cell_w);
                let usable_h = (f64::from(height) - (PAD_Y * 2.0)).max(m.cell_h);
                let new_cols = (usable_w / m.cell_w).floor().clamp(20.0, 240.0) as u16;
                let new_rows = (usable_h / m.cell_h).floor().clamp(6.0, 120.0) as u16;

                let changed = {
                    let mut s = scr.borrow_mut();
                    let old = s.dimensions();
                    s.resize(new_cols, new_rows);
                    s.dimensions() != old
                };
                if changed {
                    if let Some(f) = cb_r.borrow().as_ref() {
                        f(new_cols, new_rows);
                    }
                    widget.queue_draw();
                }
            });
        }

        // Click to focus terminal
        {
            let click = gtk4::GestureClick::new();
            let area_c = area.clone();
            click.connect_pressed(move |_, _, _, _| {
                area_c.grab_focus();
            });
            area.add_controller(click);
        }

        // Mouse wheel scrollback
        {
            let scroll =
                gtk4::EventControllerScroll::new(gtk4::EventControllerScrollFlags::VERTICAL);
            let scr = Rc::clone(&screen);
            let off_c = Rc::clone(&scroll_offset);
            let area_s = area.clone();
            scroll.connect_scroll(move |_, _, dy| {
                let max_sb = scr.borrow().scrollback_len();
                let cur = off_c.get();
                let next = if dy < 0.0 {
                    cur.saturating_add(3).min(max_sb)
                } else {
                    cur.saturating_sub(3)
                };
                if next != cur {
                    off_c.set(next);
                    area_s.queue_draw();
                }
                glib::Propagation::Stop
            });
            area.add_controller(scroll);
        }

        // Keyboard input + Ctrl+Shift+C/V clipboard support
        {
            let key_ctrl = gtk4::EventControllerKey::new();
            let scr = Rc::clone(&screen);
            let off_c = Rc::clone(&scroll_offset);
            let cb_in = Rc::clone(&on_input);
            let area_k = area.clone();
            key_ctrl.connect_key_pressed(move |_, keyval, _, state| {
                let ctrl = state.contains(gdk::ModifierType::CONTROL_MASK);
                let alt = state.contains(gdk::ModifierType::ALT_MASK);
                let shift = state.contains(gdk::ModifierType::SHIFT_MASK);

                if ctrl && shift && (keyval == gdk::Key::V || keyval == gdk::Key::v) {
                    let cb_paste = Rc::clone(&cb_in);
                    let off_paste = Rc::clone(&off_c);
                    let area_paste = area_k.clone();
                    let clipboard = WidgetExt::display(&area_k).clipboard();
                    clipboard.read_text_async(None::<&gtk4::gio::Cancellable>, move |res| {
                        if let Ok(Some(txt)) = res {
                            let normalized = txt.replace("\r\n", "\r").replace('\n', "\r");
                            off_paste.set(0);
                            area_paste.queue_draw();
                            if let Some(f) = cb_paste.borrow().as_ref() {
                                f(normalized.as_bytes());
                            }
                        }
                    });
                    return glib::Propagation::Stop;
                }

                if ctrl && shift && (keyval == gdk::Key::C || keyval == gdk::Key::c) {
                    let copied = {
                        let s = scr.borrow();
                        let (_, rows) = s.dimensions();
                        let mut lines = Vec::with_capacity(usize::from(rows));
                        for r in 0..rows {
                            lines.push(s.row_text(r).trim_end().to_string());
                        }
                        while lines.last().is_some_and(String::is_empty) {
                            lines.pop();
                        }
                        lines.join("\n")
                    };
                    if !copied.is_empty() {
                        WidgetExt::display(&area_k).clipboard().set_text(&copied);
                    }
                    return glib::Propagation::Stop;
                }

                let bytes = if let Some(name) = special_key_name(keyval) {
                    VtScreen::encode_special_key(name, ctrl, alt)
                } else if let Some(ch) = keyval.to_unicode() {
                    if ch == '\0' {
                        return glib::Propagation::Proceed;
                    }
                    let mut utf8 = [0u8; 4];
                    let text = ch.encode_utf8(&mut utf8);
                    VtScreen::encode_special_key(text, ctrl, alt)
                } else {
                    return glib::Propagation::Proceed;
                };

                if bytes.is_empty() {
                    return glib::Propagation::Proceed;
                }
                if off_c.get() != 0 {
                    off_c.set(0);
                    area_k.queue_draw();
                }
                if let Some(f) = cb_in.borrow().as_ref() {
                    f(&bytes);
                }
                glib::Propagation::Stop
            });
            area.add_controller(key_ctrl);
        }

        Self {
            area,
            screen,
            scroll_offset,
            on_input,
            on_resize,
        }
    }

    pub fn widget(&self) -> &gtk4::DrawingArea {
        &self.area
    }

    pub fn feed_bytes(&self, bytes: &[u8]) {
        self.screen.borrow_mut().feed_bytes(bytes);
        self.scroll_offset.set(0);
        self.area.queue_draw();
    }

    pub fn dimensions(&self) -> (u16, u16) {
        self.screen.borrow().dimensions()
    }

    pub fn row_text(&self, row: u16) -> String {
        self.screen.borrow().row_text(row)
    }

    pub fn connect_user_input<F: Fn(&[u8]) + 'static>(&self, cb: F) {
        *self.on_input.borrow_mut() = Some(Box::new(cb));
    }

    pub fn connect_resize_pty<F: Fn(u16, u16) + 'static>(&self, cb: F) {
        *self.on_resize.borrow_mut() = Some(Box::new(cb));
    }
}

impl Default for VtTerminalWidget {
    fn default() -> Self {
        Self::new()
    }
}

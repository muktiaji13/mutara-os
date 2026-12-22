// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors
//
// Monochrome crisp vector icon rendering via GTK4 Cairo DrawingArea.

use gtk4::cairo;
use gtk4::prelude::*;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum VectorIcon {
    BrandLogo,
    Discover,
    Search,
    Categories,
    Installed,
    Updates,
    Queue,
    Settings,
    EmptyPackage,
    EmptySearch,
    CheckCircle,
}

impl VectorIcon {
    pub fn widget(self, size: i32, color_rgba: (f64, f64, f64, f64)) -> gtk4::DrawingArea {
        let area = gtk4::DrawingArea::new();
        area.set_content_width(size);
        area.set_content_height(size);
        area.set_valign(gtk4::Align::Center);
        area.set_halign(gtk4::Align::Center);
        area.set_draw_func(move |_, cr, w, h| {
            draw_vector_icon(cr, w as f64, h as f64, self, color_rgba);
        });
        area
    }
}

fn draw_vector_icon(
    cr: &cairo::Context,
    w: f64,
    h: f64,
    icon: VectorIcon,
    (r, g, b, a): (f64, f64, f64, f64),
) {
    let s = w.min(h);
    let ox = (w - s) * 0.5;
    let oy = (h - s) * 0.5;
    cr.save().ok();
    cr.translate(ox, oy);
    cr.scale(s / 16.0, s / 16.0);
    cr.set_source_rgba(r, g, b, a);
    cr.set_line_width(1.5);
    cr.set_line_cap(cairo::LineCap::Round);
    cr.set_line_join(cairo::LineJoin::Round);

    match icon {
        VectorIcon::BrandLogo => {
            // Geometric slate store emblem (rounded bag + downward arrow)
            cr.set_source_rgba(0.145, 0.388, 0.922, 1.0); // #2563EB
            draw_rounded_rect(cr, 1.5, 4.5, 13.0, 10.0, 2.5);
            let _ = cr.fill();
            cr.set_source_rgba(0.024, 0.714, 0.831, 1.0); // #06B6D4
            cr.move_to(5.2, 4.5);
            cr.curve_to(5.2, 1.6, 10.8, 1.6, 10.8, 4.5);
            let _ = cr.stroke();
            cr.set_source_rgba(0.945, 0.961, 0.976, 1.0); // #F1F5F9
            cr.move_to(8.0, 6.8);
            cr.line_to(8.0, 11.8);
            cr.move_to(5.8, 9.8);
            cr.line_to(8.0, 12.0);
            cr.line_to(10.2, 9.8);
            let _ = cr.stroke();
        }
        VectorIcon::Discover => {
            cr.arc(8.0, 8.0, 6.0, 0.0, std::f64::consts::TAU);
            let _ = cr.stroke();
            cr.move_to(10.6, 5.4);
            cr.line_to(9.0, 9.0);
            cr.line_to(5.4, 10.6);
            cr.line_to(7.0, 7.0);
            cr.close_path();
            let _ = cr.stroke();
        }
        VectorIcon::Search => {
            cr.arc(7.0, 7.0, 4.5, 0.0, std::f64::consts::TAU);
            let _ = cr.stroke();
            cr.move_to(10.5, 10.5);
            cr.line_to(14.0, 14.0);
            let _ = cr.stroke();
        }
        VectorIcon::Categories => {
            for (x, y) in [(2.5, 2.5), (9.0, 2.5), (2.5, 9.0), (9.0, 9.0)] {
                draw_rounded_rect(cr, x, y, 4.5, 4.5, 1.0);
                let _ = cr.stroke();
            }
        }
        VectorIcon::Installed => {
            draw_rounded_rect(cr, 2.5, 3.0, 11.0, 10.0, 1.5);
            let _ = cr.stroke();
            cr.move_to(5.3, 8.2);
            cr.line_to(7.2, 10.1);
            cr.line_to(10.9, 6.1);
            let _ = cr.stroke();
        }
        VectorIcon::Updates => {
            cr.arc(8.0, 8.0, 5.5, 0.4, std::f64::consts::PI * 1.75);
            let _ = cr.stroke();
            cr.move_to(11.6, 2.7);
            cr.line_to(13.2, 4.6);
            cr.line_to(10.6, 5.0);
            let _ = cr.stroke();
        }
        VectorIcon::Queue => {
            for y in [4.0, 8.0, 12.0] {
                cr.move_to(3.0, y);
                cr.line_to(13.0, y);
            }
            let _ = cr.stroke();
        }
        VectorIcon::Settings => {
            cr.arc(8.0, 8.0, 2.6, 0.0, std::f64::consts::TAU);
            let _ = cr.stroke();
            for step in 0..6 {
                let ang = (step as f64) * std::f64::consts::TAU / 6.0;
                cr.move_to(8.0 + ang.cos() * 4.2, 8.0 + ang.sin() * 4.2);
                cr.line_to(8.0 + ang.cos() * 6.0, 8.0 + ang.sin() * 6.0);
            }
            let _ = cr.stroke();
        }
        VectorIcon::EmptyPackage => {
            cr.move_to(8.0, 2.0);
            cr.line_to(13.5, 5.0);
            cr.line_to(13.5, 11.0);
            cr.line_to(8.0, 14.0);
            cr.line_to(2.5, 11.0);
            cr.line_to(2.5, 5.0);
            cr.close_path();
            let _ = cr.stroke();
            cr.move_to(2.5, 5.0);
            cr.line_to(8.0, 8.0);
            cr.line_to(13.5, 5.0);
            cr.move_to(8.0, 8.0);
            cr.line_to(8.0, 14.0);
            let _ = cr.stroke();
        }
        VectorIcon::EmptySearch => {
            cr.arc(7.0, 7.0, 4.8, 0.0, std::f64::consts::TAU);
            let _ = cr.stroke();
            cr.move_to(10.6, 10.6);
            cr.line_to(14.0, 14.0);
            let _ = cr.stroke();
        }
        VectorIcon::CheckCircle => {
            cr.arc(8.0, 8.0, 6.0, 0.0, std::f64::consts::TAU);
            let _ = cr.stroke();
            cr.move_to(5.3, 8.2);
            cr.line_to(7.3, 10.2);
            cr.line_to(10.9, 6.1);
            let _ = cr.stroke();
        }
    }

    cr.restore().ok();
}

pub fn draw_rounded_rect(cr: &cairo::Context, x: f64, y: f64, w: f64, h: f64, r: f64) {
    let pi = std::f64::consts::PI;
    cr.new_sub_path();
    cr.arc(x + w - r, y + r, r, -pi * 0.5, 0.0);
    cr.arc(x + w - r, y + h - r, r, 0.0, pi * 0.5);
    cr.arc(x + r, y + h - r, r, pi * 0.5, pi);
    cr.arc(x + r, y + r, r, pi, pi * 1.5);
    cr.close_path();
}

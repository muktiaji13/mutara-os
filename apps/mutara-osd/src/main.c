/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "osd_core.h"

#include <cairo.h>
#include <errno.h>
#include <fcntl.h>
#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/wait.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XInput2.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MUTARA_OSD_HIDE_MS 1600
#define MUTARA_GLASS_PAD 6
#define MUTARA_BLUR_RADIUS 5
#define MUTARA_BLUR_PASSES 2

#define OSD_WIN_W (MUTARA_OSD_WIDTH + MUTARA_GLASS_PAD * 2)
#define OSD_WIN_H (MUTARA_OSD_HEIGHT + MUTARA_GLASS_PAD * 2)
#define POPUP_WIN_W (MUTARA_POPUP_WIDTH + MUTARA_GLASS_PAD * 2)
#define POPUP_WIN_H (MUTARA_POPUP_HEIGHT + MUTARA_GLASS_PAD * 2)

#define OSD_TRACK_X 46.0
#define OSD_TRACK_W 148.0
#define OSD_TRACK_H 6.0

#define POPUP_TRACK_X 46.0
#define POPUP_TRACK_W 202.0
#define POPUP_TRACK_H 6.0

typedef enum {
    OSD_KIND_BRIGHTNESS = 0,
    OSD_KIND_VOLUME = 1
} OsdKind;

typedef struct {
    bool has_backlight;
    char backlight_dir[512];
    int inotify_fd;
    int inotify_wd;

    int pa_stdout_fd;
    guint pa_io_source;
    guint pa_debounce_id;
    guint pa_reconnect_id;
    int last_vol_pct;
    bool last_vol_muted;
    bool has_vol_cache;
    bool force_vol_osd;

    cairo_pattern_t *frost_grain_pat;

    /* Bottom-center compact frosted-glass OSD pill */
    GtkWidget *osd_win;
    cairo_surface_t *osd_raw_bg;
    cairo_surface_t *osd_blur_bg;
    OsdKind osd_kind;
    int osd_pct;
    bool osd_muted;
    bool osd_hovered;
    bool osd_dragging;
    guint osd_hide_timer;

    /* Top-bar brightness status tray icon + frosted-glass quick-slider popup */
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GtkStatusIcon *tray_icon;
    G_GNUC_END_IGNORE_DEPRECATIONS
    GtkWidget *popup_win;
    cairo_surface_t *popup_raw_bg;
    cairo_surface_t *popup_blur_bg;
    int popup_pct;
    bool popup_dragging;

    /* XInput2 chord-safe Super_L tap detector + XF86Audio key watcher */
    Display *xi_dpy;
    int xi_opcode;
    KeyCode super_l_kc;
    KeyCode audio_up_kc;
    KeyCode audio_down_kc;
    KeyCode audio_mute_kc;
    MutaraSuperTapState super_tap;

    /* Preview helper flags */
    bool preview_mode;
} MutaraOsdApp;

static int mask_shift_and_bits(unsigned long mask, int *out_bits) {
    if (mask == 0) {
        *out_bits = 0;
        return 0;
    }
    int shift = 0;
    while ((mask & 1UL) == 0) {
        mask >>= 1;
        shift++;
    }
    int bits = 0;
    while ((mask & 1UL) != 0) {
        mask >>= 1;
        bits++;
    }
    *out_bits = bits;
    return shift;
}

static uint32_t scale_channel_to_u8(unsigned long px, unsigned long mask, int shift, int bits) {
    if (bits <= 0) {
        return 0;
    }
    unsigned long v = (px & mask) >> shift;
    if (bits == 8) {
        return (uint32_t)v;
    }
    unsigned long max_v = (1UL << bits) - 1UL;
    return (uint32_t)((v * 255UL + max_v / 2UL) / max_v);
}

static void add_rounded_rect_path(cairo_t *cr, double x, double y, double w, double h, double r) {
    if (r > w * 0.5) {
        r = w * 0.5;
    }
    if (r > h * 0.5) {
        r = h * 0.5;
    }
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI * 0.5);
    cairo_arc(cr, x + r, y + h - r, r, M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, M_PI * 1.5);
    cairo_close_path(cr);
}

static void fill_slate_fallback(cairo_surface_t *surf, int w, int h) {
    cairo_surface_flush(surf);
    uint32_t *pix = (uint32_t *)cairo_image_surface_get_data(surf);
    int stride = cairo_image_surface_get_stride(surf) / 4;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            pix[y * stride + x] = 0xFF0B0F19U;
        }
    }
    cairo_surface_mark_dirty(surf);
}

static void capture_frosted_backdrop(
    GdkDisplay *gdisp,
    int x,
    int y,
    int w,
    int h,
    cairo_surface_t **out_raw,
    cairo_surface_t **out_blur
) {
    if (*out_raw) {
        cairo_surface_destroy(*out_raw);
        *out_raw = NULL;
    }
    if (*out_blur) {
        cairo_surface_destroy(*out_blur);
        *out_blur = NULL;
    }
    if (!gdisp || w <= 0 || h <= 0) {
        return;
    }

    cairo_surface_t *raw = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_surface_t *blur = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    fill_slate_fallback(raw, w, h);

    Display *xdpy = GDK_DISPLAY_XDISPLAY(gdisp);
    if (xdpy) {
        Window root = DefaultRootWindow(xdpy);
        XWindowAttributes rattr;
        memset(&rattr, 0, sizeof(rattr));

        XFlush(xdpy);
        gdk_x11_display_error_trap_push(gdisp);
        Status got_attr = XGetWindowAttributes(xdpy, root, &rattr);
        if (got_attr && rattr.width > 0 && rattr.height > 0) {
            int cx0 = x < 0 ? 0 : x;
            int cy0 = y < 0 ? 0 : y;
            int cx1 = (x + w) > rattr.width ? rattr.width : (x + w);
            int cy1 = (y + h) > rattr.height ? rattr.height : (y + h);
            int cw = cx1 - cx0;
            int ch = cy1 - cy0;
            if (cw > 0 && ch > 0) {
                XImage *ximg = XGetImage(
                    xdpy, root, cx0, cy0, (unsigned int)cw, (unsigned int)ch, AllPlanes, ZPixmap
                );
                if (ximg) {
                    int r_bits = 8, g_bits = 8, b_bits = 8;
                    int r_shift = mask_shift_and_bits(ximg->red_mask, &r_bits);
                    int g_shift = mask_shift_and_bits(ximg->green_mask, &g_bits);
                    int b_shift = mask_shift_and_bits(ximg->blue_mask, &b_bits);
                    if (r_bits == 0 && g_bits == 0 && b_bits == 0) {
                        r_shift = 16;
                        r_bits = 8;
                        g_shift = 8;
                        g_bits = 8;
                        b_shift = 0;
                        b_bits = 8;
                        ximg->red_mask = 0x00FF0000UL;
                        ximg->green_mask = 0x0000FF00UL;
                        ximg->blue_mask = 0x000000FFUL;
                    }

                    cairo_surface_flush(raw);
                    uint32_t *dst = (uint32_t *)cairo_image_surface_get_data(raw);
                    int stride = cairo_image_surface_get_stride(raw) / 4;
                    int ox = cx0 - x;
                    int oy = cy0 - y;
                    for (int sy = 0; sy < ch; sy++) {
                        for (int sx = 0; sx < cw; sx++) {
                            unsigned long px = XGetPixel(ximg, sx, sy);
                            uint32_t r = scale_channel_to_u8(px, ximg->red_mask, r_shift, r_bits);
                            uint32_t g = scale_channel_to_u8(px, ximg->green_mask, g_shift, g_bits);
                            uint32_t b = scale_channel_to_u8(px, ximg->blue_mask, b_shift, b_bits);
                            dst[(oy + sy) * stride + (ox + sx)] =
                                0xFF000000U | (r << 16) | (g << 8) | b;
                        }
                    }
                    cairo_surface_mark_dirty(raw);
                    XDestroyImage(ximg);
                }
            }
        }
        gdk_x11_display_error_trap_pop_ignored(gdisp);
    }

    size_t px_count = (size_t)w * (size_t)h;
    uint32_t *tmp = (uint32_t *)malloc(px_count * sizeof(uint32_t));
    cairo_surface_flush(raw);
    cairo_surface_flush(blur);
    if (tmp &&
        cairo_image_surface_get_stride(raw) == w * 4 &&
        cairo_image_surface_get_stride(blur) == w * 4) {
        mutara_box_blur_argb32(
            (const uint32_t *)cairo_image_surface_get_data(raw),
            (uint32_t *)cairo_image_surface_get_data(blur),
            tmp,
            w,
            h,
            MUTARA_BLUR_RADIUS,
            MUTARA_BLUR_PASSES
        );
        mutara_frosted_glass_enhance_argb32(
            (uint32_t *)cairo_image_surface_get_data(blur), w, h
        );
    } else {
        fill_slate_fallback(blur, w, h);
    }
    free(tmp);
    cairo_surface_mark_dirty(blur);

    *out_raw = raw;
    *out_blur = blur;
}

static cairo_pattern_t *ensure_frost_grain_pattern(MutaraOsdApp *app) {
    if (app && app->frost_grain_pat) {
        return app->frost_grain_pat;
    }
    const int n = 64;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, n, n);
    cairo_surface_flush(surf);
    uint32_t *pix = (uint32_t *)cairo_image_surface_get_data(surf);
    int stride = cairo_image_surface_get_stride(surf) / 4;
    uint32_t rng = 0x517CC1B7U;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            rng = rng * 1664525U + 1013904223U;
            uint32_t a = (rng >> 28) % 10U; /* 0..9 premultiplied frost micro-grain (~1.8% avg) */
            pix[y * stride + x] = (a << 24) | (a << 16) | (a << 8) | a;
        }
    }
    cairo_surface_mark_dirty(surf);
    cairo_pattern_t *pat = cairo_pattern_create_for_surface(surf);
    cairo_pattern_set_extend(pat, CAIRO_EXTEND_REPEAT);
    cairo_surface_destroy(surf);
    if (app) {
        app->frost_grain_pat = pat;
    }
    return pat;
}

static void paint_frosted_glass_card(
    MutaraOsdApp *app,
    GtkWidget *widget,
    cairo_t *cr,
    int card_w,
    int card_h,
    double radius,
    cairo_surface_t *raw_bg,
    cairo_surface_t *blur_bg,
    double active_ratio,
    bool accent_glow
) {
    GdkScreen *screen = gtk_widget_get_screen(widget);
    bool composited = screen && gdk_screen_is_composited(screen) &&
                      gdk_screen_get_rgba_visual(screen) != NULL;

    double pad = (double)MUTARA_GLASS_PAD;
    double cx = pad + 0.5;
    double cy = pad + 0.5;
    double cw = (double)card_w - 1.0;
    double ch = (double)card_h - 1.0;

    cairo_save(cr);
    if (composited) {
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    } else if (raw_bg) {
        cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
        cairo_set_source_surface(cr, raw_bg, 0.0, 0.0);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    } else {
        cairo_set_source_rgb(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0);
        cairo_paint(cr);
    }
    cairo_restore(cr);

    /* Soft feathered 6px outer floating drop shadow */
    cairo_save(cr);
    for (int i = 0; i < 4; i++) {
        double expand = 4.5 - (double)i * 1.1;
        double oy = 2.2 - (double)i * 0.4;
        add_rounded_rect_path(
            cr,
            pad - expand,
            pad - expand + oy,
            (double)card_w + expand * 2.0,
            (double)card_h + expand * 2.0,
            radius + expand
        );
        cairo_set_source_rgba(cr, 2.0 / 255.0, 6.0 / 255.0, 16.0 / 255.0, 0.07);
        cairo_fill(cr);
    }
    cairo_restore(cr);

    /* Clipped frosted acrylic glass body */
    cairo_save(cr);
    add_rounded_rect_path(cr, cx, cy, cw, ch, radius);
    cairo_clip(cr);

    if (blur_bg) {
        cairo_set_source_surface(cr, blur_bg, 0.0, 0.0);
        cairo_paint_with_alpha(cr, composited ? 0.92 : 1.0);
    }

    /* Light translucent icy Slate acrylic tint (lets blurred text/borders show cleanly) */
    cairo_pattern_t *tint = cairo_pattern_create_linear(0.0, pad, 0.0, pad + (double)card_h);
    cairo_pattern_add_color_stop_rgba(tint, 0.0, 18.0 / 255.0, 28.0 / 255.0, 48.0 / 255.0, 0.24);
    cairo_pattern_add_color_stop_rgba(tint, 1.0, 11.0 / 255.0, 17.0 / 255.0, 30.0 / 255.0, 0.36);
    cairo_set_source(cr, tint);
    cairo_paint(cr);
    cairo_pattern_destroy(tint);

    /* Internal ambient slider refraction glow inside the glass */
    if (accent_glow) {
        double clamped_r = active_ratio < 0.0 ? 0.0 : (active_ratio > 1.0 ? 1.0 : active_ratio);
        double span_x = pad + 44.0 + 148.0 * clamped_r;
        double rad = fmax(74.0, (double)card_h * 1.15 + 64.0 * clamped_r);
        cairo_pattern_t *glow = cairo_pattern_create_radial(
            span_x * 0.65 + pad * 0.35 + 14.0,
            pad + (double)card_h * 0.52,
            4.0,
            span_x * 0.65 + pad * 0.35 + 14.0,
            pad + (double)card_h * 0.52,
            rad
        );
        cairo_pattern_add_color_stop_rgba(glow, 0.0, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0, 0.20);
        cairo_pattern_add_color_stop_rgba(glow, 0.45, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.14);
        cairo_pattern_add_color_stop_rgba(glow, 1.0, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.0);
        cairo_set_source(cr, glow);
        cairo_paint(cr);
        cairo_pattern_destroy(glow);
    }

    /* Angled diagonal specular glass reflection band */
    cairo_pattern_t *diag = cairo_pattern_create_linear(
        pad, pad, pad + (double)card_w * 0.65, pad + (double)card_h
    );
    cairo_pattern_add_color_stop_rgba(diag, 0.0, 1.0, 1.0, 1.0, 0.15);
    cairo_pattern_add_color_stop_rgba(diag, 0.36, 1.0, 1.0, 1.0, 0.05);
    cairo_pattern_add_color_stop_rgba(diag, 0.56, 1.0, 1.0, 1.0, 0.0);
    cairo_pattern_add_color_stop_rgba(diag, 1.0, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.06);
    cairo_set_source(cr, diag);
    cairo_paint(cr);
    cairo_pattern_destroy(diag);

    /* Procedural acrylic micro-grain texture */
    cairo_pattern_t *grain = ensure_frost_grain_pattern(app);
    if (grain) {
        cairo_set_source(cr, grain);
        cairo_paint(cr);
        if (!app) {
            cairo_pattern_destroy(grain);
        }
    }
    cairo_restore(cr);

    /* Dual-layer specular glass rim bevel */
    cairo_pattern_t *rim = cairo_pattern_create_linear(
        pad, pad, pad + (double)card_w, pad + (double)card_h
    );
    cairo_pattern_add_color_stop_rgba(rim, 0.0, 1.0, 1.0, 1.0, 0.42);
    cairo_pattern_add_color_stop_rgba(rim, 0.45, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.25);
    cairo_pattern_add_color_stop_rgba(rim, 1.0, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.18);
    add_rounded_rect_path(cr, cx, cy, cw, ch, radius);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source(cr, rim);
    cairo_stroke(cr);
    cairo_pattern_destroy(rim);

    cairo_pattern_t *inner_rim = cairo_pattern_create_linear(pad, pad, pad, pad + (double)card_h * 0.55);
    cairo_pattern_add_color_stop_rgba(inner_rim, 0.0, 1.0, 1.0, 1.0, 0.12);
    cairo_pattern_add_color_stop_rgba(inner_rim, 1.0, 1.0, 1.0, 1.0, 0.0);
    add_rounded_rect_path(cr, cx + 1.0, cy + 1.0, cw - 2.0, ch - 2.0, radius - 1.0);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source(cr, inner_rim);
    cairo_stroke(cr);
    cairo_pattern_destroy(inner_rim);
}

static void draw_sun_vector_icon(cairo_t *cr, double cx, double cy, double r, double red, double grn, double blu) {
    cairo_save(cr);
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, red, grn, blu);
    cairo_set_line_width(cr, 1.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);

    double core_r = r * 0.42;
    cairo_arc(cr, cx, cy, core_r, 0.0, 2.0 * M_PI);
    cairo_stroke(cr);

    double ray_in = r * 0.68;
    double ray_out = r * 0.96;
    for (int i = 0; i < 8; i++) {
        double ang = (double)i * (M_PI * 0.25);
        double cs = cos(ang);
        double sn = sin(ang);
        cairo_move_to(cr, cx + cs * ray_in, cy + sn * ray_in);
        cairo_line_to(cr, cx + cs * ray_out, cy + sn * ray_out);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}

static void draw_speaker_vector_icon(cairo_t *cr, double cx, double cy, int pct, bool muted) {
    cairo_save(cr);
    cairo_new_path(cr);
    if (muted) {
        cairo_set_source_rgb(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0);
    } else {
        cairo_set_source_rgb(cr, 241.0 / 255.0, 245.0 / 255.0, 249.0 / 255.0);
    }

    /* Speaker body */
    double sx = cx - 7.5;
    cairo_move_to(cr, sx, cy - 2.5);
    cairo_line_to(cr, sx + 3.0, cy - 2.5);
    cairo_line_to(cr, sx + 7.0, cy - 6.0);
    cairo_line_to(cr, sx + 7.0, cy + 6.0);
    cairo_line_to(cr, sx + 3.0, cy + 2.5);
    cairo_line_to(cr, sx, cy + 2.5);
    cairo_close_path(cr);
    cairo_fill(cr);

    cairo_set_line_width(cr, 1.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);

    if (muted) {
        cairo_set_source_rgb(cr, 220.0 / 255.0, 38.0 / 255.0, 38.0 / 255.0);
        cairo_move_to(cr, cx + 2.0, cy - 3.5);
        cairo_line_to(cr, cx + 7.5, cy + 3.5);
        cairo_move_to(cr, cx + 7.5, cy - 3.5);
        cairo_line_to(cr, cx + 2.0, cy + 3.5);
        cairo_stroke(cr);
    } else {
        double wx = cx + 0.5;
        if (pct > 0) {
            cairo_set_source_rgb(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
            cairo_arc(cr, wx, cy, 3.6, -M_PI * 0.30, M_PI * 0.30);
            cairo_stroke(cr);
        }
        if (pct >= 35) {
            cairo_arc(cr, wx, cy, 6.4, -M_PI * 0.33, M_PI * 0.33);
            cairo_stroke(cr);
        }
        if (pct >= 70) {
            cairo_arc(cr, wx, cy, 9.2, -M_PI * 0.35, M_PI * 0.35);
            cairo_stroke(cr);
        }
    }
    cairo_restore(cr);
}

static void draw_gradient_slider(
    cairo_t *cr,
    double tx,
    double ty,
    double tw,
    double th,
    int pct,
    bool dimmed
) {
    double ratio = (double)pct / 100.0;
    if (ratio < 0.0) {
        ratio = 0.0;
    }
    if (ratio > 1.0) {
        ratio = 1.0;
    }
    double r = th * 0.5;

    /* Track background (#1E293B) */
    add_rounded_rect_path(cr, tx, ty, tw, th, r);
    cairo_set_source_rgba(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0, 0.92);
    cairo_fill(cr);

    double fill_w = tw * ratio;
    if (fill_w >= 4.0) {
        cairo_save(cr);
        add_rounded_rect_path(cr, tx, ty, fill_w, th, r);
        cairo_clip(cr);
        if (dimmed) {
            cairo_set_source_rgb(cr, 100.0 / 255.0, 116.0 / 255.0, 139.0 / 255.0);
        } else {
            cairo_pattern_t *grad = cairo_pattern_create_linear(tx, 0.0, tx + tw, 0.0);
            cairo_pattern_add_color_stop_rgb(grad, 0.0, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0);
            cairo_pattern_add_color_stop_rgb(grad, 1.0, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
            cairo_set_source(cr, grad);
            cairo_paint(cr);
            cairo_pattern_destroy(grad);
        }
        cairo_restore(cr);
    }

    /* Smooth crisp thumb */
    double knob_x = tx + fill_w;
    if (knob_x < tx + 5.0) {
        knob_x = tx + 5.0;
    }
    if (knob_x > tx + tw - 5.0) {
        knob_x = tx + tw - 5.0;
    }
    double knob_y = ty + th * 0.5;
    cairo_set_source_rgba(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0, 0.55);
    cairo_arc(cr, knob_x, knob_y + 0.5, 6.2, 0.0, 2.0 * M_PI);
    cairo_fill(cr);

    cairo_set_source_rgb(
        cr,
        dimmed ? 148.0 / 255.0 : 241.0 / 255.0,
        dimmed ? 163.0 / 255.0 : 245.0 / 255.0,
        dimmed ? 184.0 / 255.0 : 249.0 / 255.0
    );
    cairo_arc(cr, knob_x, knob_y, 5.2, 0.0, 2.0 * M_PI);
    cairo_fill(cr);
}

static void draw_pango_text(
    cairo_t *cr,
    const char *font_desc_str,
    const char *text,
    double x,
    double y,
    double max_w,
    PangoAlignment align,
    double red,
    double grn,
    double blu
) {
    cairo_save(cr);
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string(font_desc_str);
    pango_layout_set_font_description(layout, desc);
    pango_layout_set_text(layout, text, -1);
    pango_layout_set_alignment(layout, align);
    if (max_w > 0.0) {
        pango_layout_set_width(layout, (int)(max_w * PANGO_SCALE));
    }

    int tw = 0, th = 0;
    pango_layout_get_pixel_size(layout, &tw, &th);
    double draw_y = y - (double)th * 0.5;
    cairo_move_to(cr, x, draw_y + 0.7);
    cairo_set_source_rgba(cr, 4.0 / 255.0, 8.0 / 255.0, 16.0 / 255.0, 0.65);
    pango_cairo_show_layout(cr, layout);
    cairo_move_to(cr, x, draw_y);
    cairo_set_source_rgb(cr, red, grn, blu);
    pango_cairo_show_layout(cr, layout);
    cairo_new_path(cr);

    pango_font_description_free(desc);
    g_object_unref(layout);
    cairo_restore(cr);
}

static void get_active_monitor_geometry(GdkRectangle *out_geom) {
    GdkDisplay *disp = gdk_display_get_default();
    GdkMonitor *mon = NULL;
    if (disp) {
        GdkSeat *seat = gdk_display_get_default_seat(disp);
        GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
        if (ptr) {
            int px = 0, py = 0;
            gdk_device_get_position(ptr, NULL, &px, &py);
            mon = gdk_display_get_monitor_at_point(disp, px, py);
        }
        if (!mon) {
            mon = gdk_display_get_primary_monitor(disp);
        }
        if (!mon) {
            mon = gdk_display_get_monitor(disp, 0);
        }
    }
    if (mon) {
        gdk_monitor_get_geometry(mon, out_geom);
    } else {
        out_geom->x = 0;
        out_geom->y = 0;
        out_geom->width = 1366;
        out_geom->height = 768;
    }
}

static gchar **build_child_envp(void) {
    gchar **envp = g_get_environ();
    envp = g_environ_setenv(envp, "LC_ALL", "C", TRUE);
    const gchar *cur_path = g_environ_getenv(envp, "PATH");
    if (!cur_path || cur_path[0] == '\0') {
        envp = g_environ_setenv(envp, "PATH", "/usr/local/bin:/usr/bin:/bin", TRUE);
    }
    if (!g_environ_getenv(envp, "XDG_RUNTIME_DIR")) {
        char rt_dir[64];
        snprintf(rt_dir, sizeof(rt_dir), "/run/user/%lu", (unsigned long)getuid());
        if (access(rt_dir, R_OK | X_OK) == 0) {
            envp = g_environ_setenv(envp, "XDG_RUNTIME_DIR", rt_dir, TRUE);
        }
    }
    return envp;
}

static void on_child_reap(GPid pid, gint status, gpointer user_data) {
    (void)status;
    (void)user_data;
    g_spawn_close_pid(pid);
}

static void run_detached_cmd(const char *const argv[]) {
    GPid pid = 0;
    GError *err = NULL;
    gchar **envp = build_child_envp();
    if (g_spawn_async(
            NULL,
            (gchar **)argv,
            envp,
            G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDOUT_TO_DEV_NULL |
                G_SPAWN_STDERR_TO_DEV_NULL,
            NULL,
            NULL,
            &pid,
            &err
        )) {
        g_child_watch_add(pid, on_child_reap, NULL);
    } else if (err) {
        g_error_free(err);
    }
    g_strfreev(envp);
}

static bool query_pactl_state(int *out_pct, bool *out_muted) {
    gchar *vol_out = NULL;
    gchar *mute_out = NULL;
    gint status = 0;
    gchar **envp = build_child_envp();

    gchar *vol_argv[] = {"pactl", "get-sink-volume", "@DEFAULT_SINK@", NULL};
    if (!g_spawn_sync(
            NULL,
            vol_argv,
            envp,
            G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
            NULL,
            NULL,
            &vol_out,
            NULL,
            &status,
            NULL
        ) ||
        status != 0) {
        g_free(vol_out);
        g_strfreev(envp);
        return false;
    }

    int pct = 0;
    bool ok_vol = mutara_parse_pactl_volume(vol_out, &pct);
    g_free(vol_out);
    if (!ok_vol) {
        g_strfreev(envp);
        return false;
    }

    bool muted = false;
    gchar *mute_argv[] = {"pactl", "get-sink-mute", "@DEFAULT_SINK@", NULL};
    if (g_spawn_sync(
            NULL,
            mute_argv,
            envp,
            G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
            NULL,
            NULL,
            &mute_out,
            NULL,
            &status,
            NULL
        ) &&
        status == 0) {
        (void)mutara_parse_pactl_mute(mute_out, &muted);
    }
    g_free(mute_out);
    g_strfreev(envp);

    *out_pct = pct;
    *out_muted = muted;
    return true;
}

static gboolean on_osd_hide_timeout(gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (app->osd_hovered || app->osd_dragging) {
        return G_SOURCE_CONTINUE;
    }
    app->osd_hide_timer = 0;
    if (app->osd_win && gtk_widget_get_visible(app->osd_win)) {
        gtk_widget_hide(app->osd_win);
    }
    return G_SOURCE_REMOVE;
}

static void reset_osd_hide_timer(MutaraOsdApp *app) {
    if (app->osd_hide_timer != 0) {
        g_source_remove(app->osd_hide_timer);
        app->osd_hide_timer = 0;
    }
    if (!app->preview_mode) {
        app->osd_hide_timer = g_timeout_add(MUTARA_OSD_HIDE_MS, on_osd_hide_timeout, app);
    }
}

static void show_osd_pill(MutaraOsdApp *app, OsdKind kind, int pct, bool muted) {
    app->osd_kind = kind;
    app->osd_pct = pct < 0 ? 0 : (pct > 150 ? 150 : pct);
    app->osd_muted = muted;

    GdkRectangle mon;
    get_active_monitor_geometry(&mon);
    int x = 0, y = 0;
    mutara_compute_osd_position(mon.x, mon.y, mon.width, mon.height, &x, &y);

    bool already_visible = gtk_widget_get_visible(app->osd_win);
    int win_x = x - MUTARA_GLASS_PAD;
    int win_y = y - MUTARA_GLASS_PAD;
    if (!already_visible) {
        capture_frosted_backdrop(
            gdk_display_get_default(),
            win_x,
            win_y,
            OSD_WIN_W,
            OSD_WIN_H,
            &app->osd_raw_bg,
            &app->osd_blur_bg
        );
        gtk_window_move(GTK_WINDOW(app->osd_win), win_x, win_y);
        gtk_widget_show_all(app->osd_win);
        if (gtk_widget_get_window(app->osd_win)) {
            gdk_window_move(gtk_widget_get_window(app->osd_win), win_x, win_y);
            gdk_window_raise(gtk_widget_get_window(app->osd_win));
        }
    } else {
        gtk_window_move(GTK_WINDOW(app->osd_win), win_x, win_y);
        gtk_widget_queue_draw(app->osd_win);
    }

    reset_osd_hide_timer(app);
}

static gboolean on_draw_osd_pill(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    int display_pct = app->osd_muted ? 0 : (app->osd_pct > 100 ? 100 : app->osd_pct);
    paint_frosted_glass_card(
        app,
        widget,
        cr,
        MUTARA_OSD_WIDTH,
        MUTARA_OSD_HEIGHT,
        MUTARA_OSD_RADIUS,
        app->osd_raw_bg,
        app->osd_blur_bg,
        (double)display_pct / 100.0,
        !app->osd_muted
    );

    cairo_save(cr);
    cairo_translate(cr, (double)MUTARA_GLASS_PAD, (double)MUTARA_GLASS_PAD);

    if (app->osd_kind == OSD_KIND_BRIGHTNESS) {
        draw_sun_vector_icon(cr, 25.0, 24.0, 9.0, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
    } else {
        draw_speaker_vector_icon(cr, 25.0, 24.0, app->osd_pct, app->osd_muted);
    }

    draw_gradient_slider(
        cr,
        OSD_TRACK_X,
        24.0 - OSD_TRACK_H * 0.5,
        OSD_TRACK_W,
        OSD_TRACK_H,
        display_pct,
        app->osd_muted
    );

    char lbl[16];
    if (app->osd_muted) {
        snprintf(lbl, sizeof(lbl), "Mute");
    } else {
        snprintf(lbl, sizeof(lbl), "%d%%", app->osd_pct);
    }
    draw_pango_text(
        cr,
        "Inter SemiBold 10",
        lbl,
        198.0,
        24.0,
        42.0,
        PANGO_ALIGN_RIGHT,
        app->osd_muted ? 148.0 / 255.0 : 241.0 / 255.0,
        app->osd_muted ? 163.0 / 255.0 : 245.0 / 255.0,
        app->osd_muted ? 184.0 / 255.0 : 249.0 / 255.0
    );

    cairo_restore(cr);
    return TRUE;
}

static void apply_osd_slider_pointer(MutaraOsdApp *app, double px) {
    double norm = (px - OSD_TRACK_X) / OSD_TRACK_W;
    if (norm < 0.0) {
        norm = 0.0;
    }
    if (norm > 1.0) {
        norm = 1.0;
    }
    int pct = (int)(norm * 100.0 + 0.5);

    if (app->osd_kind == OSD_KIND_BRIGHTNESS && app->has_backlight) {
        if (pct < MUTARA_BRIGHTNESS_MIN_PCT) {
            pct = MUTARA_BRIGHTNESS_MIN_PCT;
        }
        app->osd_pct = pct;
        app->popup_pct = pct;
        (void)mutara_write_backlight_pct(app->backlight_dir, pct, MUTARA_BRIGHTNESS_MIN_PCT);
        if (app->popup_win && gtk_widget_get_visible(app->popup_win)) {
            gtk_widget_queue_draw(app->popup_win);
        }
    } else if (app->osd_kind == OSD_KIND_VOLUME) {
        app->osd_pct = pct;
        app->osd_muted = false;
        app->last_vol_pct = pct;
        app->last_vol_muted = false;
        char vol_arg[16];
        snprintf(vol_arg, sizeof(vol_arg), "%d%%", pct);
        const char *unmute_argv[] = {"pactl", "set-sink-mute", "@DEFAULT_SINK@", "0", NULL};
        const char *set_argv[] = {"pactl", "set-sink-volume", "@DEFAULT_SINK@", vol_arg, NULL};
        run_detached_cmd(unmute_argv);
        run_detached_cmd(set_argv);
    }

    gtk_widget_queue_draw(app->osd_win);
    reset_osd_hide_timer(app);
}

static gboolean on_osd_button_press(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (ev->button == 1) {
        double lx = ev->x - (double)MUTARA_GLASS_PAD;
        if (lx < 42.0 && app->osd_kind == OSD_KIND_VOLUME) {
            const char *mute_argv[] = {"pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL};
            run_detached_cmd(mute_argv);
            reset_osd_hide_timer(app);
            return TRUE;
        }
        app->osd_dragging = true;
        apply_osd_slider_pointer(app, lx);
    }
    return TRUE;
}

static gboolean on_osd_button_release(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (ev->button == 1) {
        app->osd_dragging = false;
        reset_osd_hide_timer(app);
    }
    return TRUE;
}

static gboolean on_osd_motion(GtkWidget *w, GdkEventMotion *ev, gpointer user_data) {
    (void)w;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (app->osd_dragging) {
        apply_osd_slider_pointer(app, ev->x - (double)MUTARA_GLASS_PAD);
    }
    return TRUE;
}

static gboolean on_osd_enter(GtkWidget *w, GdkEventCrossing *ev, gpointer user_data) {
    (void)w;
    (void)ev;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->osd_hovered = true;
    return FALSE;
}

static gboolean on_osd_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer user_data) {
    (void)w;
    (void)ev;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->osd_hovered = false;
    reset_osd_hide_timer(app);
    return FALSE;
}

static gboolean on_draw_popup_slider(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    paint_frosted_glass_card(
        app,
        widget,
        cr,
        MUTARA_POPUP_WIDTH,
        MUTARA_POPUP_HEIGHT,
        MUTARA_POPUP_RADIUS,
        app->popup_raw_bg,
        app->popup_blur_bg,
        (double)app->popup_pct / 100.0,
        true
    );

    cairo_save(cr);
    cairo_translate(cr, (double)MUTARA_GLASS_PAD, (double)MUTARA_GLASS_PAD);

    draw_pango_text(
        cr,
        "Inter Medium 9",
        "Display Brightness",
        16.0,
        18.0,
        170.0,
        PANGO_ALIGN_LEFT,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );

    char pct_buf[16];
    snprintf(pct_buf, sizeof(pct_buf), "%d%%", app->popup_pct);
    draw_pango_text(
        cr,
        "Inter SemiBold 10",
        pct_buf,
        206.0,
        18.0,
        42.0,
        PANGO_ALIGN_RIGHT,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );

    draw_sun_vector_icon(cr, 25.0, 44.0, 8.5, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
    draw_gradient_slider(
        cr,
        POPUP_TRACK_X,
        44.0 - POPUP_TRACK_H * 0.5,
        POPUP_TRACK_W,
        POPUP_TRACK_H,
        app->popup_pct,
        false
    );

    cairo_restore(cr);
    return TRUE;
}

static void apply_popup_slider_pointer(MutaraOsdApp *app, double px) {
    if (!app->has_backlight) {
        return;
    }
    double norm = (px - POPUP_TRACK_X) / POPUP_TRACK_W;
    if (norm < 0.0) {
        norm = 0.0;
    }
    if (norm > 1.0) {
        norm = 1.0;
    }
    int pct = (int)(norm * 100.0 + 0.5);
    if (pct < MUTARA_BRIGHTNESS_MIN_PCT) {
        pct = MUTARA_BRIGHTNESS_MIN_PCT;
    }
    app->popup_pct = pct;
    (void)mutara_write_backlight_pct(app->backlight_dir, pct, MUTARA_BRIGHTNESS_MIN_PCT);
    gtk_widget_queue_draw(app->popup_win);
}

static gboolean on_popup_button_press(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    double lx = ev->x - (double)MUTARA_GLASS_PAD;
    double ly = ev->y - (double)MUTARA_GLASS_PAD;
    if (ev->button == 1 && ly >= 26.0) {
        app->popup_dragging = true;
        apply_popup_slider_pointer(app, lx);
    }
    return TRUE;
}

static gboolean on_popup_button_release(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (ev->button == 1) {
        app->popup_dragging = false;
    }
    return TRUE;
}

static gboolean on_popup_motion(GtkWidget *w, GdkEventMotion *ev, gpointer user_data) {
    (void)w;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (app->popup_dragging) {
        apply_popup_slider_pointer(app, ev->x - (double)MUTARA_GLASS_PAD);
    }
    return TRUE;
}

static gboolean on_popup_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer user_data) {
    (void)ev;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->popup_dragging = false;
    if (!app->preview_mode) {
        gtk_widget_hide(w);
    }
    return FALSE;
}

static gboolean on_popup_key_press(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (ev->keyval == GDK_KEY_Escape) {
        app->popup_dragging = false;
        gtk_widget_hide(w);
        return TRUE;
    }
    return FALSE;
}

static GdkPixbuf *render_tray_sun_pixbuf(int size) {
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    draw_sun_vector_icon(
        cr,
        (double)size * 0.5,
        (double)size * 0.5,
        (double)size * 0.43,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );
    cairo_destroy(cr);
    GdkPixbuf *pb = gdk_pixbuf_get_from_surface(surf, 0, 0, size, size);
    cairo_surface_destroy(surf);
    return pb;
}

static void update_tray_tooltip(MutaraOsdApp *app) {
    if (!app->tray_icon || !app->has_backlight) {
        return;
    }
    char tip[64];
    snprintf(tip, sizeof(tip), "Display Brightness: %d%%", app->popup_pct);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_status_icon_set_tooltip_text(app->tray_icon, tip);
    G_GNUC_END_IGNORE_DEPRECATIONS
}

static void show_popup_slider(MutaraOsdApp *app, bool toggle_if_visible) {
    if (!app->has_backlight) {
        return;
    }
    if (toggle_if_visible && gtk_widget_get_visible(app->popup_win)) {
        gtk_widget_hide(app->popup_win);
        return;
    }

    int cur_pct = app->popup_pct;
    (void)mutara_read_backlight(app->backlight_dir, NULL, NULL, &cur_pct);
    app->popup_pct = cur_pct;

    GdkRectangle mon;
    get_active_monitor_geometry(&mon);

    bool has_icon_rect = false;
    GdkRectangle icon_rect = {0, 0, 0, 0};
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (app->tray_icon) {
        has_icon_rect = gtk_status_icon_get_geometry(app->tray_icon, NULL, &icon_rect, NULL);
    }
    G_GNUC_END_IGNORE_DEPRECATIONS

    int px = 0, py = 0;
    mutara_compute_popup_position(
        mon.x,
        mon.y,
        mon.width,
        mon.height,
        has_icon_rect,
        icon_rect.x,
        icon_rect.y,
        icon_rect.width,
        icon_rect.height,
        &px,
        &py
    );

    int win_px = px - MUTARA_GLASS_PAD;
    int win_py = py - MUTARA_GLASS_PAD;
    capture_frosted_backdrop(
        gdk_display_get_default(),
        win_px,
        win_py,
        POPUP_WIN_W,
        POPUP_WIN_H,
        &app->popup_raw_bg,
        &app->popup_blur_bg
    );
    gtk_window_move(GTK_WINDOW(app->popup_win), win_px, win_py);
    gtk_widget_show_all(app->popup_win);
    if (gtk_widget_get_window(app->popup_win)) {
        gdk_window_move(gtk_widget_get_window(app->popup_win), win_px, win_py);
    }
    gtk_window_present(GTK_WINDOW(app->popup_win));
}

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void on_tray_activate(GtkStatusIcon *icon, gpointer user_data) {
    (void)icon;
    show_popup_slider((MutaraOsdApp *)user_data, true);
}

static gboolean on_tray_scroll(GtkStatusIcon *icon, GdkEventScroll *ev, gpointer user_data) {
    (void)icon;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (!app->has_backlight) {
        return FALSE;
    }
    int delta = 0;
    if (ev->direction == GDK_SCROLL_UP) {
        delta = MUTARA_BRIGHTNESS_STEP_PCT;
    } else if (ev->direction == GDK_SCROLL_DOWN) {
        delta = -MUTARA_BRIGHTNESS_STEP_PCT;
    } else if (ev->direction == GDK_SCROLL_SMOOTH) {
        if (ev->delta_y < -0.1) {
            delta = MUTARA_BRIGHTNESS_STEP_PCT;
        } else if (ev->delta_y > 0.1) {
            delta = -MUTARA_BRIGHTNESS_STEP_PCT;
        }
    }
    if (delta != 0) {
        int new_pct = 0;
        (void)mutara_step_backlight_pct(
            app->backlight_dir, delta, MUTARA_BRIGHTNESS_MIN_PCT, &new_pct
        );
    }
    return TRUE;
}
G_GNUC_END_IGNORE_DEPRECATIONS

static gboolean on_backlight_inotify(gint fd, GIOCondition cond, gpointer user_data) {
    (void)cond;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    char buf[1024];
    bool saw_event = false;
    for (;;) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n > 0) {
            saw_event = true;
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }

    if (saw_event && app->has_backlight) {
        int pct = 0;
        if (mutara_read_backlight(app->backlight_dir, NULL, NULL, &pct)) {
            app->popup_pct = pct;
            update_tray_tooltip(app);
            if (app->popup_win && gtk_widget_get_visible(app->popup_win)) {
                gtk_widget_queue_draw(app->popup_win);
            }
            show_osd_pill(app, OSD_KIND_BRIGHTNESS, pct, false);
        }
    }
    return G_SOURCE_CONTINUE;
}

static void start_pulse_watch(MutaraOsdApp *app);

static gboolean on_pa_reconnect_timer(gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->pa_reconnect_id = 0;
    if (app->pa_io_source == 0 && app->pa_stdout_fd < 0) {
        start_pulse_watch(app);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_pa_debounce_timer(gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->pa_debounce_id = 0;
    bool force = app->force_vol_osd;
    app->force_vol_osd = false;

    int pct = 0;
    bool muted = false;
    if (!query_pactl_state(&pct, &muted)) {
        return G_SOURCE_REMOVE;
    }
    if (!app->has_vol_cache) {
        app->has_vol_cache = true;
        app->last_vol_pct = pct;
        app->last_vol_muted = muted;
        if (force) {
            show_osd_pill(app, OSD_KIND_VOLUME, pct, muted);
        }
        return G_SOURCE_REMOVE;
    }
    if (force || pct != app->last_vol_pct || muted != app->last_vol_muted) {
        app->last_vol_pct = pct;
        app->last_vol_muted = muted;
        show_osd_pill(app, OSD_KIND_VOLUME, pct, muted);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_pa_subscribe_io(gint fd, GIOCondition cond, gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    char buf[2048];
    bool trigger_check = false;
    for (;;) {
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            if (strstr(buf, "'change' on sink") || strstr(buf, "'new' on sink") ||
                strstr(buf, "server")) {
                trigger_check = true;
            }
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }

    if (trigger_check && app->pa_debounce_id == 0) {
        app->pa_debounce_id = g_timeout_add(20, on_pa_debounce_timer, app);
    }

    if (cond & (G_IO_HUP | G_IO_ERR)) {
        app->pa_io_source = 0;
        close(fd);
        app->pa_stdout_fd = -1;
        if (app->pa_reconnect_id == 0 && !app->preview_mode) {
            app->pa_reconnect_id = g_timeout_add_seconds(2, on_pa_reconnect_timer, app);
        }
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void start_backlight_watch(MutaraOsdApp *app) {
    app->inotify_fd = -1;
    app->inotify_wd = -1;
    app->has_backlight = mutara_discover_backlight(
        NULL, app->backlight_dir, sizeof(app->backlight_dir)
    );
    if (!app->has_backlight) {
        return;
    }

    int cur_pct = 50;
    (void)mutara_read_backlight(app->backlight_dir, NULL, NULL, &cur_pct);
    app->popup_pct = cur_pct;

    char watch_path[600];
    snprintf(watch_path, sizeof(watch_path), "%s/brightness", app->backlight_dir);
    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd >= 0) {
        int wd = inotify_add_watch(fd, watch_path, IN_MODIFY | IN_CLOSE_WRITE);
        if (wd >= 0) {
            app->inotify_fd = fd;
            app->inotify_wd = wd;
            g_unix_fd_add(fd, G_IO_IN, on_backlight_inotify, app);
        } else {
            close(fd);
        }
    }
}

static void start_pulse_watch(MutaraOsdApp *app) {
    app->pa_stdout_fd = -1;
    int init_pct = 0;
    bool init_muted = false;
    if (query_pactl_state(&init_pct, &init_muted)) {
        app->has_vol_cache = true;
        app->last_vol_pct = init_pct;
        app->last_vol_muted = init_muted;
    }

    gchar *argv[] = {"pactl", "subscribe", NULL};
    gchar **envp = build_child_envp();
    GPid child_pid = 0;
    gint out_fd = -1;
    GError *err = NULL;
    if (g_spawn_async_with_pipes(
            NULL,
            argv,
            envp,
            G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDERR_TO_DEV_NULL,
            NULL,
            NULL,
            &child_pid,
            NULL,
            &out_fd,
            NULL,
            &err
        )) {
        g_child_watch_add(child_pid, on_child_reap, NULL);
        int flags = fcntl(out_fd, F_GETFL, 0);
        if (flags >= 0) {
            fcntl(out_fd, F_SETFL, flags | O_NONBLOCK);
        }
        app->pa_stdout_fd = out_fd;
        app->pa_io_source = g_unix_fd_add(out_fd, G_IO_IN | G_IO_HUP | G_IO_ERR, on_pa_subscribe_io, app);
    } else {
        if (err) {
            g_error_free(err);
        }
        if (app->pa_reconnect_id == 0 && !app->preview_mode) {
            app->pa_reconnect_id = g_timeout_add_seconds(2, on_pa_reconnect_timer, app);
        }
    }
    g_strfreev(envp);
}

static gboolean on_xi_io_ready(gint fd, GIOCondition cond, gpointer user_data) {
    (void)fd;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (!app->xi_dpy || (cond & (G_IO_HUP | G_IO_ERR))) {
        return G_SOURCE_REMOVE;
    }

    while (XPending(app->xi_dpy) > 0) {
        XEvent ev;
        XNextEvent(app->xi_dpy, &ev);
        if (ev.xcookie.type == GenericEvent && ev.xcookie.extension == app->xi_opcode &&
            XGetEventData(app->xi_dpy, &ev.xcookie)) {
            const XIRawEvent *raw = (const XIRawEvent *)ev.xcookie.data;
            if (raw) {
                int evtype = ev.xcookie.evtype;
                KeyCode detail_kc = (KeyCode)raw->detail;
                bool is_super = detail_kc == app->super_l_kc;
                int64_t now_us = (int64_t)g_get_monotonic_time();
                if (evtype == XI_RawKeyPress) {
                    bool is_repeat = (raw->flags & XIKeyRepeat) != 0;
                    if (is_super && is_repeat) {
                        mutara_super_tap_on_button_press(&app->super_tap);
                    } else {
                        mutara_super_tap_on_key_press(&app->super_tap, is_super, now_us);
                    }
                    if ((app->audio_up_kc && detail_kc == app->audio_up_kc) ||
                        (app->audio_down_kc && detail_kc == app->audio_down_kc) ||
                        (app->audio_mute_kc && detail_kc == app->audio_mute_kc)) {
                        app->force_vol_osd = true;
                        if (app->pa_debounce_id != 0) {
                            g_source_remove(app->pa_debounce_id);
                        }
                        app->pa_debounce_id = g_timeout_add(35, on_pa_debounce_timer, app);
                    }
                } else if (evtype == XI_RawButtonPress) {
                    mutara_super_tap_on_button_press(&app->super_tap);
                } else if (evtype == XI_RawKeyRelease) {
                    if (mutara_super_tap_on_key_release(
                            &app->super_tap, is_super, now_us, 450000
                        )) {
                        const char *whisker_argv[] = {"xfce4-popup-whiskermenu", NULL};
                        run_detached_cmd(whisker_argv);
                    }
                }
            }
            XFreeEventData(app->xi_dpy, &ev.xcookie);
        }
    }
    return G_SOURCE_CONTINUE;
}

static void start_super_tap_watch(MutaraOsdApp *app) {
    Display *xdpy = XOpenDisplay(NULL);
    if (!xdpy) {
        return;
    }
    int xi_opcode = 0, ev_base = 0, err_base = 0;
    if (!XQueryExtension(xdpy, "XInputExtension", &xi_opcode, &ev_base, &err_base)) {
        XCloseDisplay(xdpy);
        return;
    }
    int major = 2, minor = 0;
    if (XIQueryVersion(xdpy, &major, &minor) != Success) {
        XCloseDisplay(xdpy);
        return;
    }
    KeyCode super_kc = XKeysymToKeycode(xdpy, XK_Super_L);
    if (super_kc == 0) {
        XCloseDisplay(xdpy);
        return;
    }

    unsigned char mask_bits[XIMaskLen(XI_LASTEVENT)];
    memset(mask_bits, 0, sizeof(mask_bits));
    XISetMask(mask_bits, XI_RawKeyPress);
    XISetMask(mask_bits, XI_RawKeyRelease);
    XISetMask(mask_bits, XI_RawButtonPress);

    XIEventMask evmask;
    evmask.deviceid = XIAllMasterDevices;
    evmask.mask_len = (int)sizeof(mask_bits);
    evmask.mask = mask_bits;

    XISelectEvents(xdpy, DefaultRootWindow(xdpy), &evmask, 1);
    XFlush(xdpy);

    app->xi_dpy = xdpy;
    app->xi_opcode = xi_opcode;
    app->super_l_kc = super_kc;
    KeySym ks_up = XStringToKeysym("XF86AudioRaiseVolume");
    KeySym ks_dn = XStringToKeysym("XF86AudioLowerVolume");
    KeySym ks_mt = XStringToKeysym("XF86AudioMute");
    app->audio_up_kc = ks_up ? XKeysymToKeycode(xdpy, ks_up) : 0;
    app->audio_down_kc = ks_dn ? XKeysymToKeycode(xdpy, ks_dn) : 0;
    app->audio_mute_kc = ks_mt ? XKeysymToKeycode(xdpy, ks_mt) : 0;
    memset(&app->super_tap, 0, sizeof(app->super_tap));
    g_unix_fd_add(ConnectionNumber(xdpy), G_IO_IN | G_IO_HUP | G_IO_ERR, on_xi_io_ready, app);
}

static GtkWidget *create_frosted_window(
    GtkWindowType type,
    GdkWindowTypeHint hint,
    int w,
    int h,
    bool accept_focus
) {
    GtkWidget *win = gtk_window_new(type);
    GdkScreen *screen = gtk_widget_get_screen(win);
    GdkVisual *rgba = screen ? gdk_screen_get_rgba_visual(screen) : NULL;
    if (rgba) {
        gtk_widget_set_visual(win, rgba);
    }
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    gtk_window_set_accept_focus(GTK_WINDOW(win), accept_focus ? TRUE : FALSE);
    gtk_window_set_focus_on_map(GTK_WINDOW(win), accept_focus ? TRUE : FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(win), hint);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(win), TRUE);
    gtk_widget_set_app_paintable(win, TRUE);
    gtk_widget_set_size_request(win, w, h);
    gtk_window_set_default_size(GTK_WINDOW(win), w, h);
    gtk_widget_add_events(
        win,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
            GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK | GDK_KEY_PRESS_MASK |
            GDK_FOCUS_CHANGE_MASK
    );
    return win;
}

static void init_osd_windows(MutaraOsdApp *app) {
    app->osd_win = create_frosted_window(
        GTK_WINDOW_POPUP,
        GDK_WINDOW_TYPE_HINT_NOTIFICATION,
        OSD_WIN_W,
        OSD_WIN_H,
        false
    );
    g_signal_connect(app->osd_win, "draw", G_CALLBACK(on_draw_osd_pill), app);
    g_signal_connect(app->osd_win, "button-press-event", G_CALLBACK(on_osd_button_press), app);
    g_signal_connect(app->osd_win, "button-release-event", G_CALLBACK(on_osd_button_release), app);
    g_signal_connect(app->osd_win, "motion-notify-event", G_CALLBACK(on_osd_motion), app);
    g_signal_connect(app->osd_win, "enter-notify-event", G_CALLBACK(on_osd_enter), app);
    g_signal_connect(app->osd_win, "leave-notify-event", G_CALLBACK(on_osd_leave), app);

    app->popup_win = create_frosted_window(
        GTK_WINDOW_TOPLEVEL,
        GDK_WINDOW_TYPE_HINT_UTILITY,
        POPUP_WIN_W,
        POPUP_WIN_H,
        true
    );
    g_signal_connect(app->popup_win, "draw", G_CALLBACK(on_draw_popup_slider), app);
    g_signal_connect(app->popup_win, "button-press-event", G_CALLBACK(on_popup_button_press), app);
    g_signal_connect(
        app->popup_win, "button-release-event", G_CALLBACK(on_popup_button_release), app
    );
    g_signal_connect(app->popup_win, "motion-notify-event", G_CALLBACK(on_popup_motion), app);
    g_signal_connect(app->popup_win, "focus-out-event", G_CALLBACK(on_popup_focus_out), app);
    g_signal_connect(app->popup_win, "key-press-event", G_CALLBACK(on_popup_key_press), app);
}

static bool acquire_single_instance_lock(Display **out_dpy, Window *out_holder) {
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        return true;
    }
    Atom sel = XInternAtom(dpy, "_MUTARA_OSD_S0", False);
    Window existing = XGetSelectionOwner(dpy, sel);
    if (existing != None) {
        XCloseDisplay(dpy);
        return false;
    }
    Window holder = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), -10, -10, 1, 1, 0, 0, 0);
    XSetSelectionOwner(dpy, sel, holder, CurrentTime);
    XFlush(dpy);
    if (XGetSelectionOwner(dpy, sel) != holder) {
        XDestroyWindow(dpy, holder);
        XCloseDisplay(dpy);
        return false;
    }
    *out_dpy = dpy;
    *out_holder = holder;
    return true;
}

static int cmd_toggle_desktop(void) {
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "mutara-osd: cannot open X display\n");
        return 1;
    }
    Window root = DefaultRootWindow(dpy);
    Atom net_showing = XInternAtom(dpy, "_NET_SHOWING_DESKTOP", False);

    Atom actual_type = None;
    int actual_format = 0;
    unsigned long nitems = 0;
    unsigned long bytes_after = 0;
    unsigned char *prop = NULL;
    long current = 0;

    int rc = XGetWindowProperty(
        dpy,
        root,
        net_showing,
        0,
        1,
        False,
        XA_CARDINAL,
        &actual_type,
        &actual_format,
        &nitems,
        &bytes_after,
        &prop
    );
    if (rc == Success && prop && actual_format == 32 && nitems >= 1) {
        current = *(const long *)prop;
    }
    if (prop) {
        XFree(prop);
    }

    long next_state = current ? 0L : 1L;
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.serial = 0;
    ev.xclient.send_event = True;
    ev.xclient.message_type = net_showing;
    ev.xclient.window = root;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = next_state;
    ev.xclient.data.l[1] = 0;

    XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XSync(dpy, False);
    XCloseDisplay(dpy);
    return 0;
}

static int cmd_brightness_adjust(int mode, int set_pct) {
    char dir[512];
    if (!mutara_discover_backlight(NULL, dir, sizeof(dir))) {
        fprintf(stderr, "mutara-osd: no backlight device found\n");
        return 1;
    }
    bool ok = false;
    if (mode > 0) {
        ok = mutara_step_backlight_pct(dir, MUTARA_BRIGHTNESS_STEP_PCT, MUTARA_BRIGHTNESS_MIN_PCT, NULL);
    } else if (mode < 0) {
        ok = mutara_step_backlight_pct(dir, -MUTARA_BRIGHTNESS_STEP_PCT, MUTARA_BRIGHTNESS_MIN_PCT, NULL);
    } else {
        ok = mutara_write_backlight_pct(dir, set_pct, MUTARA_BRIGHTNESS_MIN_PCT);
    }
    return ok ? 0 : 1;
}

static int cmd_volume_adjust(const char *action) {
    gchar **envp = build_child_envp();
    gint status = 1;
    if (strcmp(action, "mute") == 0) {
        gchar *argv[] = {"pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL};
        g_spawn_sync(
            NULL,
            argv,
            envp,
            G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
            NULL,
            NULL,
            NULL,
            NULL,
            &status,
            NULL
        );
    } else {
        gchar *argv[] = {"pactl", "set-sink-volume", "@DEFAULT_SINK@", (gchar *)action, NULL};
        g_spawn_sync(
            NULL,
            argv,
            envp,
            G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
            NULL,
            NULL,
            NULL,
            NULL,
            &status,
            NULL
        );
    }
    g_strfreev(envp);
    return status == 0 ? 0 : 1;
}

static void paint_preview_backdrop_window(int width, int height) {
    /* Realistic Dark-Mode Chat UI (#0E1117 + #30363D border + grey text) behind left/center
     * PLUS colorful Slate/Blue/Cyan cards behind right half + popup so frosted diffusion shows on both. */
    GtkWidget *bg = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(bg), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(bg), width, height);
    gtk_window_move(GTK_WINDOW(bg), 0, 0);
    gtk_widget_set_app_paintable(bg, TRUE);

    cairo_surface_t *canvas = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
    cairo_t *cr = cairo_create(canvas);

    cairo_set_source_rgb(cr, 14.0 / 255.0, 17.0 / 255.0, 23.0 / 255.0);
    cairo_paint(cr);

    /* Colorful bands crossing right edge of bottom pill & top-right popup */
    cairo_set_source_rgba(cr, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.85);
    cairo_rectangle(cr, (double)width * 0.5 + 16.0, (double)height - 165.0, 74.0, 155.0);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0, 0.85);
    cairo_rectangle(cr, (double)width * 0.5 + 78.0, (double)height - 155.0, 44.0, 145.0);
    cairo_fill(cr);

    /* Dark Antigravity-style chat box crossing behind bottom-center pill */
    double box_x = (double)width * 0.5 - 240.0;
    double box_y = (double)height - 140.0;
    add_rounded_rect_path(cr, box_x, box_y, 330.0, 96.0, 12.0);
    cairo_set_source_rgb(cr, 20.0 / 255.0, 24.0 / 255.0, 33.0 / 255.0);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgb(cr, 56.0 / 255.0, 66.0 / 255.0, 82.0 / 255.0);
    cairo_stroke(cr);

    draw_pango_text(
        cr,
        "Inter 10",
        "Ask anything, @ to mention, / for workflows...",
        box_x + 18.0,
        box_y + 38.0,
        290.0,
        PANGO_ALIGN_LEFT,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );
    draw_pango_text(
        cr,
        "Inter 9",
        "Orchestrator Gemini Carbon High",
        box_x + 18.0,
        box_y + 68.0,
        290.0,
        PANGO_ALIGN_LEFT,
        180.0 / 255.0,
        192.0 / 255.0,
        208.0 / 255.0
    );

    cairo_set_source_rgba(cr, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.78);
    cairo_rectangle(cr, (double)width - 210.0, 20.0, 90.0, 110.0);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0, 0.78);
    cairo_rectangle(cr, (double)width - 130.0, 20.0, 50.0, 110.0);
    cairo_fill(cr);

    /* Top panel bar mock at y=0..32 */
    cairo_set_source_rgb(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0);
    cairo_rectangle(cr, 0.0, 0.0, (double)width, 32.0);
    cairo_fill(cr);
    draw_sun_vector_icon(
        cr, (double)width - 96.0, 16.0, 7.0, 241.0 / 255.0, 245.0 / 255.0, 249.0 / 255.0
    );

    cairo_destroy(cr);

    GdkPixbuf *bg_pb = gdk_pixbuf_get_from_surface(canvas, 0, 0, width, height);
    cairo_surface_destroy(canvas);
    GtkWidget *img = gtk_image_new_from_pixbuf(bg_pb);
    g_object_unref(bg_pb);
    gtk_container_add(GTK_CONTAINER(bg), img);
    gtk_widget_show_all(bg);

    for (int i = 0; i < 40; i++) {
        while (gtk_events_pending()) {
            gtk_main_iteration();
        }
        g_usleep(8000);
    }
}

static int run_preview_screenshot(
    const char *mode,
    int pct,
    bool muted,
    const char *out_path
) {
    GdkRectangle mon;
    get_active_monitor_geometry(&mon);
    paint_preview_backdrop_window(mon.width, mon.height);

    MutaraOsdApp app;
    memset(&app, 0, sizeof(app));
    app.preview_mode = true;
    app.has_backlight = true;
    app.popup_pct = pct;
    init_osd_windows(&app);

    if (strcmp(mode, "brightness") == 0) {
        show_osd_pill(&app, OSD_KIND_BRIGHTNESS, pct, false);
    } else if (strcmp(mode, "volume") == 0) {
        show_osd_pill(&app, OSD_KIND_VOLUME, pct, muted);
    } else if (strcmp(mode, "popup") == 0) {
        int px = 0, py = 0;
        mutara_compute_popup_position(
            mon.x,
            mon.y,
            mon.width,
            mon.height,
            true,
            mon.width - 104,
            0,
            16,
            32,
            &px,
            &py
        );
        int win_px = px - MUTARA_GLASS_PAD;
        int win_py = py - MUTARA_GLASS_PAD;
        capture_frosted_backdrop(
            gdk_display_get_default(),
            win_px,
            win_py,
            POPUP_WIN_W,
            POPUP_WIN_H,
            &app.popup_raw_bg,
            &app.popup_blur_bg
        );
        gtk_window_move(GTK_WINDOW(app.popup_win), win_px, win_py);
        gtk_widget_show_all(app.popup_win);
        if (gtk_widget_get_window(app.popup_win)) {
            gdk_window_move(gtk_widget_get_window(app.popup_win), win_px, win_py);
        }
        show_osd_pill(&app, OSD_KIND_BRIGHTNESS, pct, false);
    }

    for (int i = 0; i < 40; i++) {
        while (gtk_events_pending()) {
            gtk_main_iteration();
        }
        g_usleep(8000);
    }

    GdkWindow *root = gdk_get_default_root_window();
    GdkPixbuf *pb = gdk_pixbuf_get_from_window(root, 0, 0, mon.width, mon.height);
    if (!pb) {
        fprintf(stderr, "mutara-osd: failed to capture preview screenshot\n");
        return 1;
    }
    GError *err = NULL;
    if (!gdk_pixbuf_save(pb, out_path, "png", &err, NULL)) {
        fprintf(
            stderr,
            "mutara-osd: failed to save PNG '%s': %s\n",
            out_path,
            err ? err->message : "unknown"
        );
        if (err) {
            g_error_free(err);
        }
        g_object_unref(pb);
        return 1;
    }
    g_object_unref(pb);
    return 0;
}

int main(int argc, char **argv) {
    /* Fast path CLI commands without GTK/daemon overhead */
    if (argc >= 2) {
        if (strcmp(argv[1], "--toggle-desktop") == 0) {
            return cmd_toggle_desktop();
        }
        if (strcmp(argv[1], "--brightness-up") == 0) {
            return cmd_brightness_adjust(1, 0);
        }
        if (strcmp(argv[1], "--brightness-down") == 0) {
            return cmd_brightness_adjust(-1, 0);
        }
        if (strcmp(argv[1], "--brightness-set") == 0 && argc >= 3) {
            return cmd_brightness_adjust(0, atoi(argv[2]));
        }
        if (strcmp(argv[1], "--volume-up") == 0) {
            return cmd_volume_adjust("+5%");
        }
        if (strcmp(argv[1], "--volume-down") == 0) {
            return cmd_volume_adjust("-5%");
        }
        if (strcmp(argv[1], "--volume-mute") == 0) {
            return cmd_volume_adjust("mute");
        }
    }

    gtk_init(&argc, &argv);

    if (argc >= 4 && strcmp(argv[1], "--preview-osd-brightness") == 0) {
        return run_preview_screenshot("brightness", atoi(argv[2]), false, argv[3]);
    }
    if (argc >= 5 && strcmp(argv[1], "--preview-osd-volume") == 0) {
        return run_preview_screenshot("volume", atoi(argv[2]), atoi(argv[3]) != 0, argv[4]);
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-popup-slider") == 0) {
        return run_preview_screenshot("popup", atoi(argv[2]), false, argv[3]);
    }

    Display *lock_dpy = NULL;
    Window lock_win = None;
    if (!acquire_single_instance_lock(&lock_dpy, &lock_win)) {
        return 0;
    }

    MutaraOsdApp app;
    memset(&app, 0, sizeof(app));
    start_backlight_watch(&app);
    start_pulse_watch(&app);
    start_super_tap_watch(&app);
    init_osd_windows(&app);

    if (app.has_backlight) {
        GdkPixbuf *sun_pb = render_tray_sun_pixbuf(16);
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        app.tray_icon = gtk_status_icon_new_from_pixbuf(sun_pb);
        gtk_status_icon_set_name(app.tray_icon, "mutara-osd-brightness");
        gtk_status_icon_set_visible(app.tray_icon, TRUE);
        update_tray_tooltip(&app);
        g_signal_connect(app.tray_icon, "activate", G_CALLBACK(on_tray_activate), &app);
        g_signal_connect(app.tray_icon, "scroll-event", G_CALLBACK(on_tray_scroll), &app);
        G_GNUC_END_IGNORE_DEPRECATIONS
        g_object_unref(sun_pb);
    }

    gtk_main();

    if (lock_dpy) {
        if (lock_win != None) {
            XDestroyWindow(lock_dpy, lock_win);
        }
        XCloseDisplay(lock_dpy);
    }
    return 0;
}

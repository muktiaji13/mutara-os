/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "switcher.h"
#include "osd_core.h"

#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SW_PAD 18
#define SW_GAP 12
#define SW_HEADER_H 24
#define SW_FOOTER_H 40
#define SW_RADIUS 14.0
#define SW_REFRESH_MS 83
#define SW_WATCHDOG_MS 100

struct MutaraSwitcher {
    GtkWidget *win;
    Display *xdpy;
    MutaraSwitcherEmptyCb empty_cb;
    void *user_data;

    bool is_open;
    bool preview_mode;
    MutaraVisualStyle style;
    MutaraSwitcherMode mode;

    int current_ws;
    MutaraWindowItem items[MUTARA_MAX_SWITCHER_WINDOWS];
    cairo_surface_t *live_previews[MUTARA_MAX_SWITCHER_WINDOWS];
    int item_count;
    int selected_idx;
    int hovered_idx;

    int max_cols;
    int visible_cols;
    int visible_rows;
    int card_w;
    int card_h;
    int inner_w;
    int inner_h;

    KeyCode alt_l_kc;
    KeyCode alt_r_kc;
    guint refresh_timer_id;
    guint watchdog_timer_id;

    MutaraSnapshotCache snap_cache;
    cairo_surface_t *raw_bg;
    cairo_surface_t *blur_bg;
};

static void free_live_previews(MutaraSwitcher *sw) {
    for (int i = 0; i < MUTARA_MAX_SWITCHER_WINDOWS; i++) {
        if (sw->live_previews[i]) {
            cairo_surface_destroy(sw->live_previews[i]);
            sw->live_previews[i] = NULL;
        }
    }
}

static void stop_switcher_timers(MutaraSwitcher *sw) {
    if (sw->refresh_timer_id != 0) {
        g_source_remove(sw->refresh_timer_id);
        sw->refresh_timer_id = 0;
    }
    if (sw->watchdog_timer_id != 0) {
        g_source_remove(sw->watchdog_timer_id);
        sw->watchdog_timer_id = 0;
    }
}

static void compute_switcher_layout(MutaraSwitcher *sw, int mon_w) {
    int count = sw->item_count;
    if (count < 1) {
        count = 1;
    }
    if (sw->mode == MUTARA_SWITCHER_LIVE_PREVIEW) {
        sw->card_w = MUTARA_PREVIEW_W + 16;
        sw->card_h = MUTARA_PREVIEW_H + 46;
        sw->max_cols = (mon_w >= 1600) ? 6 : 5;
    } else {
        sw->card_w = 152;
        sw->card_h = 110;
        sw->max_cols = (mon_w >= 1600) ? 7 : 6;
    }

    int max_visible = sw->max_cols * 2;
    int shown = count < max_visible ? count : max_visible;
    sw->visible_cols = shown < sw->max_cols ? shown : sw->max_cols;
    sw->visible_rows = (shown + sw->max_cols - 1) / sw->max_cols;
    if (sw->visible_rows < 1) {
        sw->visible_rows = 1;
    }
    sw->inner_w = sw->visible_cols * sw->card_w + (sw->visible_cols - 1) * SW_GAP + SW_PAD * 2;
    if (sw->inner_w < 340) {
        sw->inner_w = 340;
    }
    sw->inner_h =
        SW_PAD + SW_HEADER_H + sw->visible_rows * sw->card_h + (sw->visible_rows - 1) * SW_GAP +
        SW_FOOTER_H;
}

static int window_page_offset(const MutaraSwitcher *sw) {
    int max_visible = sw->max_cols * 2;
    if (sw->item_count <= max_visible) {
        return 0;
    }
    return (sw->selected_idx / max_visible) * max_visible;
}

static void get_sw_card_rect(const MutaraSwitcher *sw, int vis_idx, GdkRectangle *out) {
    int row = vis_idx / sw->visible_cols;
    int col = vis_idx % sw->visible_cols;
    int items_in_row = sw->item_count - window_page_offset(sw) - row * sw->visible_cols;
    if (items_in_row > sw->visible_cols) {
        items_in_row = sw->visible_cols;
    }
    if (items_in_row < 1) {
        items_in_row = 1;
    }
    int row_total_w = items_in_row * sw->card_w + (items_in_row - 1) * SW_GAP;
    int row_x0 = MUTARA_GLASS_PAD + (sw->inner_w - row_total_w) / 2;

    out->x = row_x0 + col * (sw->card_w + SW_GAP);
    out->y = MUTARA_GLASS_PAD + SW_PAD + SW_HEADER_H + row * (sw->card_h + SW_GAP);
    out->width = sw->card_w;
    out->height = sw->card_h;
}

static int hit_test_sw_card(const MutaraSwitcher *sw, double ex, double ey) {
    int offset = window_page_offset(sw);
    int max_visible = sw->max_cols * 2;
    int shown = sw->item_count - offset;
    if (shown > max_visible) {
        shown = max_visible;
    }
    for (int v = 0; v < shown; v++) {
        GdkRectangle rc;
        get_sw_card_rect(sw, v, &rc);
        if (ex >= rc.x && ex <= rc.x + rc.width && ey >= rc.y && ey <= rc.y + rc.height) {
            return offset + v;
        }
    }
    return -1;
}

static bool point_inside_sw_box(const MutaraSwitcher *sw, double ex, double ey) {
    return ex >= MUTARA_GLASS_PAD && ex <= MUTARA_GLASS_PAD + sw->inner_w &&
           ey >= MUTARA_GLASS_PAD && ey <= MUTARA_GLASS_PAD + sw->inner_h;
}

static void refresh_live_previews_once(MutaraSwitcher *sw) {
    if (!sw->is_open || sw->mode != MUTARA_SWITCHER_LIVE_PREVIEW || !sw->xdpy || sw->preview_mode) {
        return;
    }
    int offset = window_page_offset(sw);
    int max_visible = sw->max_cols * 2;
    int shown = sw->item_count - offset;
    if (shown > max_visible) {
        shown = max_visible;
    }
    for (int v = 0; v < shown; v++) {
        int idx = offset + v;
        if (sw->items[idx].is_minimized) {
            continue;
        }
        cairo_surface_t *cap = mutara_x11_capture_window_preview(
            sw->xdpy, sw->items[idx].xid, MUTARA_PREVIEW_W, MUTARA_PREVIEW_H
        );
        if (cap) {
            if (sw->live_previews[idx]) {
                cairo_surface_destroy(sw->live_previews[idx]);
            }
            sw->live_previews[idx] = cap;
            mutara_snapshot_cache_store(&sw->snap_cache, sw->items[idx].xid, cap);
        }
    }
}

static gboolean on_sw_refresh_timer(gpointer user_data) {
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    if (!sw->is_open || sw->mode != MUTARA_SWITCHER_LIVE_PREVIEW) {
        sw->refresh_timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    if (sw->xdpy) {
        Atom cm_atom = XInternAtom(sw->xdpy, "_NET_WM_CM_S0", False);
        if (XGetSelectionOwner(sw->xdpy, cm_atom) != None) {
            refresh_live_previews_once(sw);
            gtk_widget_queue_draw(sw->win);
        }
    }
    return G_SOURCE_CONTINUE;
}

static bool is_alt_key_held_x11(Display *dpy, KeyCode alt_l, KeyCode alt_r) {
    if (!dpy || (alt_l == 0 && alt_r == 0)) {
        return true;
    }
    char keys[32];
    memset(keys, 0, sizeof(keys));
    XQueryKeymap(dpy, keys);
    bool l_down = alt_l && ((keys[alt_l >> 3] & (1 << (alt_l & 7))) != 0);
    bool r_down = alt_r && ((keys[alt_r >> 3] & (1 << (alt_r & 7))) != 0);
    return l_down || r_down;
}

static gboolean on_sw_alt_watchdog(gpointer user_data) {
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    if (!sw->is_open) {
        sw->watchdog_timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    if (!is_alt_key_held_x11(sw->xdpy, sw->alt_l_kc, sw->alt_r_kc)) {
        mutara_switcher_close(sw, true);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void draw_minimized_badge(cairo_t *cr, double x, double y) {
    mutara_add_rounded_rect_path(cr, x, y, 58.0, 16.0, 8.0);
    cairo_set_source_rgba(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0, 0.85);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.35);
    cairo_stroke(cr);
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 7",
        "Minimized",
        x,
        y + 8.0,
        58.0,
        PANGO_ALIGN_CENTER,
        true,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );
}

static gboolean on_sw_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    mutara_paint_surface_card(
        widget,
        cr,
        sw->style,
        sw->inner_w,
        sw->inner_h,
        SW_RADIUS,
        sw->raw_bg,
        sw->blur_bg,
        0.5,
        sw->style == MUTARA_STYLE_GLASS
    );

    double px = (double)MUTARA_GLASS_PAD;
    double py = (double)MUTARA_GLASS_PAD;

    char hdr_left[64];
    snprintf(hdr_left, sizeof(hdr_left), "Workspace %d Applications", sw->current_ws + 1);
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 9",
        hdr_left,
        px + (double)SW_PAD,
        py + (double)SW_PAD + 8.0,
        (double)sw->inner_w * 0.55,
        PANGO_ALIGN_LEFT,
        true,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );

    const char *mode_txt = (sw->mode == MUTARA_SWITCHER_LIVE_PREVIEW) ? "Live Preview" : "Compact";
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 8",
        mode_txt,
        px + (double)sw->inner_w - (double)SW_PAD - 120.0,
        py + (double)SW_PAD + 8.0,
        120.0,
        PANGO_ALIGN_RIGHT,
        true,
        6.0 / 255.0,
        182.0 / 255.0,
        212.0 / 255.0
    );

    int offset = window_page_offset(sw);
    int max_visible = sw->max_cols * 2;
    int shown = sw->item_count - offset;
    if (shown > max_visible) {
        shown = max_visible;
    }

    for (int v = 0; v < shown; v++) {
        int idx = offset + v;
        const MutaraWindowItem *wi = &sw->items[idx];
        GdkRectangle rc;
        get_sw_card_rect(sw, v, &rc);
        bool is_sel = (idx == sw->selected_idx);
        bool is_hov = (idx == sw->hovered_idx);

        cairo_save(cr);
        mutara_add_rounded_rect_path(cr, rc.x, rc.y, rc.width, rc.height, 10.0);
        if (is_sel) {
            cairo_set_source_rgba(cr, 24.0 / 255.0, 34.0 / 255.0, 53.0 / 255.0, 0.94);
        } else if (is_hov) {
            cairo_set_source_rgba(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0, 0.88);
        } else {
            cairo_set_source_rgba(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0, 0.78);
        }
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, is_sel ? 2.0 : 1.0);
        if (is_sel) {
            cairo_set_source_rgb(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0);
        } else {
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.22);
        }
        cairo_stroke(cr);

        if (sw->mode == MUTARA_SWITCHER_LIVE_PREVIEW) {
            double thumb_x = (double)rc.x + 8.0;
            double thumb_y = (double)rc.y + 8.0;
            double thumb_w = (double)MUTARA_PREVIEW_W;
            double thumb_h = (double)MUTARA_PREVIEW_H;

            cairo_surface_t *thumb = sw->live_previews[idx];
            if (!thumb) {
                thumb = mutara_snapshot_cache_lookup(&sw->snap_cache, wi->xid);
            }

            cairo_save(cr);
            mutara_add_rounded_rect_path(cr, thumb_x, thumb_y, thumb_w, thumb_h, 6.0);
            cairo_clip(cr);
            if (thumb) {
                double tw = (double)cairo_image_surface_get_width(thumb);
                double th = (double)cairo_image_surface_get_height(thumb);
                cairo_save(cr);
                cairo_translate(cr, thumb_x, thumb_y);
                if (tw > 0.0 && th > 0.0) {
                    cairo_scale(cr, thumb_w / tw, thumb_h / th);
                }
                cairo_set_source_surface(cr, thumb, 0.0, 0.0);
                cairo_paint_with_alpha(cr, wi->is_minimized ? 0.55 : 1.0);
                cairo_restore(cr);
            } else {
                cairo_set_source_rgb(cr, 15.0 / 255.0, 23.0 / 255.0, 42.0 / 255.0);
                cairo_paint(cr);
                if (wi->icon) {
                    double iw = (double)cairo_image_surface_get_width(wi->icon);
                    double ih = (double)cairo_image_surface_get_height(wi->icon);
                    cairo_save(cr);
                    cairo_translate(
                        cr, thumb_x + (thumb_w - 42.0) * 0.5, thumb_y + (thumb_h - 42.0) * 0.5
                    );
                    if (iw > 0.0 && ih > 0.0) {
                        cairo_scale(cr, 42.0 / iw, 42.0 / ih);
                    }
                    cairo_set_source_surface(cr, wi->icon, 0.0, 0.0);
                    cairo_paint(cr);
                    cairo_restore(cr);
                }
            }
            cairo_restore(cr);

            mutara_add_rounded_rect_path(cr, thumb_x, thumb_y, thumb_w, thumb_h, 6.0);
            cairo_set_line_width(cr, 1.0);
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.16);
            cairo_stroke(cr);

            if (wi->is_minimized) {
                draw_minimized_badge(cr, thumb_x + thumb_w - 64.0, thumb_y + 6.0);
            }

            /* Bottom icon + app/window title inside Live Preview card */
            double icon_x = (double)rc.x + 10.0;
            double icon_y = thumb_y + thumb_h + 9.0;
            if (wi->icon) {
                double iw = (double)cairo_image_surface_get_width(wi->icon);
                double ih = (double)cairo_image_surface_get_height(wi->icon);
                cairo_save(cr);
                cairo_translate(cr, icon_x, icon_y);
                if (iw > 0.0 && ih > 0.0) {
                    cairo_scale(cr, 18.0 / iw, 18.0 / ih);
                }
                cairo_set_source_surface(cr, wi->icon, 0.0, 0.0);
                cairo_paint(cr);
                cairo_restore(cr);
            }
            mutara_draw_pango_text(
                cr,
                "Inter Medium 9",
                wi->title,
                icon_x + 24.0,
                icon_y + 9.0,
                (double)rc.width - 42.0,
                PANGO_ALIGN_LEFT,
                true,
                241.0 / 255.0,
                245.0 / 255.0,
                249.0 / 255.0
            );
        } else {
            /* Compact Mode: 48x48 centered icon + clean title/tab + minimized badge */
            double icon_x = (double)rc.x + ((double)rc.width - 48.0) * 0.5;
            double icon_y = (double)rc.y + 14.0;
            if (wi->icon) {
                double iw = (double)cairo_image_surface_get_width(wi->icon);
                double ih = (double)cairo_image_surface_get_height(wi->icon);
                cairo_save(cr);
                cairo_translate(cr, icon_x, icon_y);
                if (iw > 0.0 && ih > 0.0) {
                    cairo_scale(cr, 48.0 / iw, 48.0 / ih);
                }
                cairo_set_source_surface(cr, wi->icon, 0.0, 0.0);
                cairo_paint_with_alpha(cr, wi->is_minimized ? 0.65 : 1.0);
                cairo_restore(cr);
            } else {
                mutara_add_rounded_rect_path(cr, icon_x, icon_y, 48.0, 48.0, 10.0);
                cairo_set_source_rgb(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0);
                cairo_fill_preserve(cr);
                cairo_set_line_width(cr, 1.0);
                cairo_set_source_rgb(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0);
                cairo_stroke(cr);
            }
            if (wi->is_minimized) {
                draw_minimized_badge(cr, (double)rc.x + (double)rc.width - 66.0, (double)rc.y + 8.0);
            }
            mutara_draw_pango_text(
                cr,
                "Inter Medium 9",
                wi->title,
                (double)rc.x + 10.0,
                (double)rc.y + 82.0,
                (double)rc.width - 20.0,
                PANGO_ALIGN_CENTER,
                true,
                241.0 / 255.0,
                245.0 / 255.0,
                249.0 / 255.0
            );
        }
        cairo_restore(cr);
    }

    if (sw->item_count > 0 && sw->selected_idx >= 0 && sw->selected_idx < sw->item_count) {
        const MutaraWindowItem *sel = &sw->items[sw->selected_idx];
        mutara_draw_pango_text(
            cr,
            "Inter SemiBold 10",
            sel->title,
            px + (double)SW_PAD,
            py + (double)sw->inner_h - 19.0,
            (double)sw->inner_w - (double)SW_PAD * 2.0,
            PANGO_ALIGN_CENTER,
            true,
            241.0 / 255.0,
            245.0 / 255.0,
            249.0 / 255.0
        );
    }
    return TRUE;
}

static gboolean on_sw_key_press(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    (void)w;
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    if (!sw->is_open || sw->item_count <= 0) {
        return FALSE;
    }
    if (ev->keyval == GDK_KEY_Escape) {
        mutara_switcher_close(sw, false);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        mutara_switcher_close(sw, true);
        return TRUE;
    }
    int delta = 0;
    if (ev->keyval == GDK_KEY_Tab || ev->keyval == GDK_KEY_Right || ev->keyval == GDK_KEY_Down) {
        delta = (ev->state & GDK_SHIFT_MASK) ? -1 : +1;
    } else if (ev->keyval == GDK_KEY_ISO_Left_Tab || ev->keyval == GDK_KEY_Left ||
               ev->keyval == GDK_KEY_Up) {
        delta = -1;
    }
    if (delta != 0) {
        sw->selected_idx = mutara_workspace_cycle(sw->selected_idx, sw->item_count, delta);
        gtk_widget_queue_draw(sw->win);
    }
    return TRUE;
}

static gboolean on_sw_key_release(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    (void)w;
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    if (!sw->is_open) {
        return FALSE;
    }
    if (ev->keyval == GDK_KEY_Alt_L || ev->keyval == GDK_KEY_Alt_R ||
        ev->keyval == GDK_KEY_Meta_L || ev->keyval == GDK_KEY_Meta_R) {
        mutara_switcher_close(sw, true);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_sw_button_press(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    if (!sw->is_open) {
        return FALSE;
    }
    if (!point_inside_sw_box(sw, ev->x, ev->y)) {
        mutara_switcher_close(sw, false);
        return TRUE;
    }
    int hit = hit_test_sw_card(sw, ev->x, ev->y);
    if (ev->button == 1 && hit >= 0) {
        sw->selected_idx = hit;
        mutara_switcher_close(sw, true);
    }
    return TRUE;
}

static gboolean on_sw_motion(GtkWidget *w, GdkEventMotion *ev, gpointer user_data) {
    (void)w;
    MutaraSwitcher *sw = (MutaraSwitcher *)user_data;
    if (!sw->is_open) {
        return FALSE;
    }
    int hit = hit_test_sw_card(sw, ev->x, ev->y);
    if (hit != sw->hovered_idx) {
        sw->hovered_idx = hit;
        gtk_widget_queue_draw(sw->win);
    }
    return TRUE;
}

MutaraSwitcher *mutara_switcher_create(MutaraSwitcherEmptyCb empty_cb, void *user_data) {
    MutaraSwitcher *sw = calloc(1, sizeof(*sw));
    if (!sw) {
        return NULL;
    }
    sw->empty_cb = empty_cb;
    sw->user_data = user_data;
    sw->hovered_idx = -1;

    GtkWidget *win = gtk_window_new(GTK_WINDOW_POPUP);
    GdkScreen *screen = gtk_widget_get_screen(win);
    GdkVisual *rgba = screen ? gdk_screen_get_rgba_visual(screen) : NULL;
    if (rgba) {
        gtk_widget_set_visual(win, rgba);
    }
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    gtk_window_set_accept_focus(GTK_WINDOW(win), TRUE);
    gtk_window_set_focus_on_map(GTK_WINDOW(win), TRUE);
    gtk_window_set_type_hint(GTK_WINDOW(win), GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(win), TRUE);
    gtk_widget_set_app_paintable(win, TRUE);
    gtk_widget_add_events(
        win,
        GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK | GDK_KEY_PRESS_MASK |
            GDK_KEY_RELEASE_MASK | GDK_LEAVE_NOTIFY_MASK
    );

    g_signal_connect(win, "draw", G_CALLBACK(on_sw_draw), sw);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_sw_key_press), sw);
    g_signal_connect(win, "key-release-event", G_CALLBACK(on_sw_key_release), sw);
    g_signal_connect(win, "button-press-event", G_CALLBACK(on_sw_button_press), sw);
    g_signal_connect(win, "motion-notify-event", G_CALLBACK(on_sw_motion), sw);

    sw->win = win;
    return sw;
}

void mutara_switcher_destroy(MutaraSwitcher *sw) {
    if (!sw) {
        return;
    }
    mutara_switcher_close(sw, false);
    mutara_snapshot_cache_clear(&sw->snap_cache);
    if (sw->raw_bg) {
        cairo_surface_destroy(sw->raw_bg);
    }
    if (sw->blur_bg) {
        cairo_surface_destroy(sw->blur_bg);
    }
    if (sw->win) {
        gtk_widget_destroy(sw->win);
    }
    free(sw);
}

bool mutara_switcher_is_open(const MutaraSwitcher *sw) {
    return sw && sw->is_open;
}

void mutara_switcher_open_or_step(
    MutaraSwitcher *sw,
    Display *xdpy,
    MutaraVisualStyle style,
    MutaraSwitcherMode mode,
    int step_dir,
    bool preview_mode
) {
    if (!sw) {
        return;
    }
    int dir = (step_dir < 0) ? -1 : +1;
    if (sw->is_open && sw->item_count > 0) {
        sw->selected_idx = mutara_workspace_cycle(sw->selected_idx, sw->item_count, dir);
        gtk_widget_queue_draw(sw->win);
        return;
    }

    sw->xdpy = xdpy ? xdpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    sw->style = style;
    sw->mode = mode;
    sw->preview_mode = preview_mode;
    sw->hovered_idx = -1;

    MutaraWorkspaceInfo ws_info;
    if (!mutara_x11_query_workspaces(sw->xdpy, &ws_info)) {
        ws_info.count = 4;
        ws_info.current = 0;
    }
    sw->current_ws = ws_info.current;

    mutara_x11_free_window_items(sw->items, sw->item_count);
    free_live_previews(sw);
    sw->item_count = mutara_x11_query_windows(
        sw->xdpy, sw->current_ws, sw->items, MUTARA_MAX_SWITCHER_WINDOWS, true
    );
    MutaraWindowItem all_ws_items[64];
    memset(all_ws_items, 0, sizeof(all_ws_items));
    int all_ws_count = mutara_x11_query_windows(sw->xdpy, -1, all_ws_items, 64, true);
    mutara_snapshot_cache_prune(&sw->snap_cache, all_ws_items, all_ws_count);
    mutara_x11_free_window_items(all_ws_items, all_ws_count);

    if (sw->item_count == 0) {
        if (sw->empty_cb) {
            sw->empty_cb(ws_info.current, ws_info.count, sw->user_data);
        }
        return;
    }

    if (dir < 0) {
        sw->selected_idx = sw->item_count - 1;
    } else {
        sw->selected_idx = (sw->item_count > 1) ? 1 : 0;
    }

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    compute_switcher_layout(sw, mon.width);

    int total_w = sw->inner_w + MUTARA_GLASS_PAD * 2;
    int total_h = sw->inner_h + MUTARA_GLASS_PAD * 2;
    int wx = mon.x + (mon.width - total_w) / 2;
    int wy = mon.y + (mon.height - total_h) / 2;

    if (sw->style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(), wx, wy, total_w, total_h, &sw->raw_bg, &sw->blur_bg
        );
    } else {
        if (sw->raw_bg) {
            cairo_surface_destroy(sw->raw_bg);
            sw->raw_bg = NULL;
        }
        if (sw->blur_bg) {
            cairo_surface_destroy(sw->blur_bg);
            sw->blur_bg = NULL;
        }
    }

    gtk_widget_set_size_request(sw->win, total_w, total_h);
    gtk_window_resize(GTK_WINDOW(sw->win), total_w, total_h);
    gtk_window_move(GTK_WINDOW(sw->win), wx, wy);
    sw->is_open = true;

    if (sw->mode == MUTARA_SWITCHER_LIVE_PREVIEW) {
        refresh_live_previews_once(sw);
    }

    gtk_widget_show_all(sw->win);
    mutara_apply_rounded_window_shape(sw->win, sw->inner_w, sw->inner_h, SW_RADIUS);
    GdkDisplay *disp = gtk_widget_get_display(sw->win);
    GdkWindow *gw = gtk_widget_get_window(sw->win);
    if (gw) {
        gdk_window_move(gw, wx, wy);
        gdk_window_raise(gw);
    }
    gtk_window_present_with_time(GTK_WINDOW(sw->win), GDK_CURRENT_TIME);
    gtk_widget_grab_focus(sw->win);
    if (disp) {
        gdk_display_sync(disp);
    }
    if (sw->xdpy) {
        XSync(sw->xdpy, False);
    }

    if (!preview_mode) {
        if (disp && gw) {
            GdkSeat *seat = gdk_display_get_default_seat(disp);
            if (seat) {
                GdkGrabStatus st = gdk_seat_grab(
                    seat,
                    gw,
                    GDK_SEAT_CAPABILITY_ALL_POINTING | GDK_SEAT_CAPABILITY_KEYBOARD,
                    TRUE,
                    NULL,
                    NULL,
                    NULL,
                    NULL
                );
                if (st != GDK_GRAB_SUCCESS) {
                    g_usleep(15000);
                    gdk_display_sync(disp);
                    XSync(GDK_DISPLAY_XDISPLAY(disp), False);
                    gdk_seat_grab(
                        seat,
                        gw,
                        GDK_SEAT_CAPABILITY_ALL_POINTING | GDK_SEAT_CAPABILITY_KEYBOARD,
                        TRUE,
                        NULL,
                        NULL,
                        NULL,
                        NULL
                    );
                }
            }
            Display *xdpy_g = GDK_DISPLAY_XDISPLAY(disp);
            Window xw = GDK_WINDOW_XID(gw);
            if (XGrabKeyboard(xdpy_g, xw, True, GrabModeAsync, GrabModeAsync, CurrentTime) != GrabSuccess) {
                g_usleep(15000);
                XSync(xdpy_g, False);
                XGrabKeyboard(xdpy_g, xw, True, GrabModeAsync, GrabModeAsync, CurrentTime);
            }
            if (XGrabPointer(
                    xdpy_g,
                    xw,
                    True,
                    ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                    GrabModeAsync,
                    GrabModeAsync,
                    None,
                    None,
                    CurrentTime
                ) != GrabSuccess) {
                g_usleep(15000);
                XSync(xdpy_g, False);
                XGrabPointer(
                    xdpy_g,
                    xw,
                    True,
                    ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                    GrabModeAsync,
                    GrabModeAsync,
                    None,
                    None,
                    CurrentTime
                );
            }
            XFlush(xdpy_g);
        }

        sw->alt_l_kc = XKeysymToKeycode(sw->xdpy, XK_Alt_L);
        sw->alt_r_kc = XKeysymToKeycode(sw->xdpy, XK_Alt_R);
        stop_switcher_timers(sw);
        if (sw->mode == MUTARA_SWITCHER_LIVE_PREVIEW) {
            sw->refresh_timer_id = g_timeout_add(SW_REFRESH_MS, on_sw_refresh_timer, sw);
        }
        sw->watchdog_timer_id = g_timeout_add(SW_WATCHDOG_MS, on_sw_alt_watchdog, sw);
    }
    gtk_widget_queue_draw(sw->win);
}

void mutara_switcher_close(MutaraSwitcher *sw, bool commit) {
    if (!sw) {
        return;
    }
    bool was_open = sw->is_open;
    Window target_xid = None;
    if (was_open && commit && sw->selected_idx >= 0 && sw->selected_idx < sw->item_count) {
        target_xid = sw->items[sw->selected_idx].xid;
    }
    sw->is_open = false;
    sw->hovered_idx = -1;
    stop_switcher_timers(sw);

    if (was_open && !sw->preview_mode && sw->win) {
        GdkDisplay *disp = gtk_widget_get_display(sw->win);
        GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
        if (seat) {
            gdk_seat_ungrab(seat);
        }
        if (disp) {
            XUngrabKeyboard(GDK_DISPLAY_XDISPLAY(disp), CurrentTime);
            XUngrabPointer(GDK_DISPLAY_XDISPLAY(disp), CurrentTime);
            XFlush(GDK_DISPLAY_XDISPLAY(disp));
        }
    }
    if (sw->win && gtk_widget_get_visible(sw->win)) {
        gtk_widget_hide(sw->win);
    }
    free_live_previews(sw);
    mutara_x11_free_window_items(sw->items, sw->item_count);
    sw->item_count = 0;

    if (was_open && commit && target_xid != None && sw->xdpy) {
        mutara_x11_activate_window(sw->xdpy, target_xid);
    }
}

static cairo_surface_t *make_mock_app_preview(double r, double g, double b, bool is_video) {
    cairo_surface_t *surf = cairo_image_surface_create(
        CAIRO_FORMAT_ARGB32, MUTARA_PREVIEW_W, MUTARA_PREVIEW_H
    );
    cairo_t *cr = cairo_create(surf);
    cairo_set_source_rgb(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0);
    cairo_paint(cr);
    cairo_set_source_rgba(cr, r, g, b, 0.25);
    cairo_rectangle(cr, 0.0, 0.0, MUTARA_PREVIEW_W, 20.0);
    cairo_fill(cr);
    if (is_video) {
        cairo_set_source_rgb(cr, r, g, b);
        mutara_add_rounded_rect_path(cr, 18.0, 26.0, 132.0, 74.0, 6.0);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_move_to(cr, 78.0, 52.0);
        cairo_line_to(cr, 78.0, 74.0);
        cairo_line_to(cr, 96.0, 63.0);
        cairo_close_path(cr);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0);
        mutara_add_rounded_rect_path(cr, 156.0, 26.0, 42.0, 74.0, 4.0);
        cairo_fill(cr);
    } else {
        cairo_set_source_rgb(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0);
        mutara_add_rounded_rect_path(cr, 12.0, 28.0, 184.0, 18.0, 4.0);
        cairo_fill(cr);
        mutara_add_rounded_rect_path(cr, 12.0, 52.0, 140.0, 18.0, 4.0);
        cairo_fill(cr);
        mutara_add_rounded_rect_path(cr, 12.0, 76.0, 160.0, 18.0, 4.0);
        cairo_fill(cr);
    }
    cairo_destroy(cr);
    return surf;
}

void mutara_switcher_populate_preview_mock(
    MutaraSwitcher *sw,
    MutaraVisualStyle style,
    MutaraSwitcherMode mode
) {
    if (!sw) {
        return;
    }
    sw->style = style;
    sw->mode = mode;
    sw->preview_mode = true;
    sw->current_ws = 0;

    mutara_x11_free_window_items(sw->items, sw->item_count);
    free_live_previews(sw);
    memset(sw->items, 0, sizeof(sw->items));
    sw->item_count = 3;
    sw->selected_idx = 1;

    const char *titles[3] = {
        "YouTube - MutaraOS Showcase Video - Mozilla Firefox",
        "MutaraControlCenter - src/ui/pages/settings.rs",
        "Downloads - Dolphin"
    };
    const char *icons[3] = {"firefox", "mutara-control-center", "system-file-manager"};
    bool mins[3] = {false, false, true};
    for (int i = 0; i < 3; i++) {
        sw->items[i].xid = (Window)(200 + i);
        sw->items[i].desktop = 0;
        sw->items[i].is_minimized = mins[i];
        snprintf(sw->items[i].title, sizeof(sw->items[i].title), "%s", titles[i]);
        GtkIconTheme *th = gtk_icon_theme_get_default();
        if (th) {
            GdkPixbuf *pb = gtk_icon_theme_load_icon(th, icons[i], 48, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
            if (!pb) {
                pb = gtk_icon_theme_load_icon(th, "application-x-executable", 48, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
            }
            if (pb) {
                sw->items[i].icon = gdk_cairo_surface_create_from_pixbuf(pb, 1, NULL);
                g_object_unref(pb);
            }
        }
    }
    if (mode == MUTARA_SWITCHER_LIVE_PREVIEW) {
        sw->live_previews[0] = make_mock_app_preview(0.92, 0.20, 0.25, true);
        sw->live_previews[1] = make_mock_app_preview(0.15, 0.39, 0.92, false);
        sw->live_previews[2] = make_mock_app_preview(0.02, 0.71, 0.83, false);
    }

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    compute_switcher_layout(sw, mon.width);
    int total_w = sw->inner_w + MUTARA_GLASS_PAD * 2;
    int total_h = sw->inner_h + MUTARA_GLASS_PAD * 2;
    int wx = mon.x + (mon.width - total_w) / 2;
    int wy = mon.y + (mon.height - total_h) / 2;

    if (sw->style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(), wx, wy, total_w, total_h, &sw->raw_bg, &sw->blur_bg
        );
    } else {
        if (sw->raw_bg) {
            cairo_surface_destroy(sw->raw_bg);
            sw->raw_bg = NULL;
        }
        if (sw->blur_bg) {
            cairo_surface_destroy(sw->blur_bg);
            sw->blur_bg = NULL;
        }
    }
    gtk_widget_set_size_request(sw->win, total_w, total_h);
    gtk_window_resize(GTK_WINDOW(sw->win), total_w, total_h);
    gtk_window_move(GTK_WINDOW(sw->win), wx, wy);
    sw->is_open = true;
    gtk_widget_show_all(sw->win);
    mutara_apply_rounded_window_shape(sw->win, sw->inner_w, sw->inner_h, SW_RADIUS);
    if (gtk_widget_get_window(sw->win)) {
        gdk_window_move(gtk_widget_get_window(sw->win), wx, wy);
        gdk_window_raise(gtk_widget_get_window(sw->win));
    }
    gtk_widget_queue_draw(sw->win);
}

GtkWidget *mutara_switcher_widget(MutaraSwitcher *sw) {
    return sw ? sw->win : NULL;
}

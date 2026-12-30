/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "workspace_overview.h"
#include "osd_core.h"

#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OV_MAX_COLS 4
#define OV_PAD_X 20
#define OV_HEADER_H 42
#define OV_FOOTER_H 28
#define OV_GAP 14
#define OV_RADIUS 14.0

struct MutaraWorkspaceOverview {
    GtkWidget *win;
    Display *xdpy;
    MutaraOverviewSwitchCb switch_cb;
    void *user_data;

    bool is_open;
    bool preview_mode;
    MutaraVisualStyle style;
    MutaraWorkspaceInfo ws_info;
    MutaraWindowItem wins[64];
    int win_count;
    int selected_ws;
    int hovered_ws;
    int previous_ws;

    int mon_w;
    int mon_h;
    int card_w;
    int card_h;
    int inner_w;
    int inner_h;

    cairo_surface_t *raw_bg;
    cairo_surface_t *blur_bg;
};

static void compute_overview_layout(MutaraWorkspaceOverview *ov, int mon_w, int mon_h) {
    int count = ov->ws_info.count;
    if (count < 1) {
        count = 4;
    }
    if (count > 4) {
        count = 4;
    }
    ov->mon_w = mon_w > 0 ? mon_w : 1366;
    ov->mon_h = mon_h > 0 ? mon_h : 768;
    ov->card_w = (ov->mon_w >= 1600) ? 248 : 216;
    ov->card_h = (ov->mon_w >= 1600) ? 168 : 148;
    ov->inner_w = count * ov->card_w + (count - 1) * OV_GAP + OV_PAD_X * 2;
    ov->inner_h = OV_HEADER_H + ov->card_h + OV_PAD_X + OV_FOOTER_H;
}

static void get_ov_card_rect(const MutaraWorkspaceOverview *ov, int idx, GdkRectangle *out) {
    out->x = MUTARA_GLASS_PAD + OV_PAD_X + idx * (ov->card_w + OV_GAP);
    out->y = MUTARA_GLASS_PAD + OV_HEADER_H;
    out->width = ov->card_w;
    out->height = ov->card_h;
}

static int hit_test_ov_card(const MutaraWorkspaceOverview *ov, double ex, double ey) {
    int count = ov->ws_info.count < 4 ? ov->ws_info.count : 4;
    for (int i = 0; i < count; i++) {
        GdkRectangle rc;
        get_ov_card_rect(ov, i, &rc);
        if (ex >= rc.x && ex <= rc.x + rc.width && ey >= rc.y && ey <= rc.y + rc.height) {
            return i;
        }
    }
    return -1;
}

static bool point_inside_ov_box(const MutaraWorkspaceOverview *ov, double ex, double ey) {
    return ex >= MUTARA_GLASS_PAD && ex <= MUTARA_GLASS_PAD + ov->inner_w &&
           ey >= MUTARA_GLASS_PAD && ey <= MUTARA_GLASS_PAD + ov->inner_h;
}

static void release_ov_grabs(MutaraWorkspaceOverview *ov) {
    if (!ov->win) {
        return;
    }
    GdkDisplay *disp = gtk_widget_get_display(ov->win);
    GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
    if (seat) {
        gdk_seat_ungrab(seat);
    }
    GdkWindow *gw = gtk_widget_get_window(ov->win);
    if (gw && ov->xdpy) {
        XUngrabKeyboard(GDK_DISPLAY_XDISPLAY(disp), CurrentTime);
        XUngrabPointer(GDK_DISPLAY_XDISPLAY(disp), CurrentTime);
        XFlush(GDK_DISPLAY_XDISPLAY(disp));
    }
}

static gboolean on_ov_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraWorkspaceOverview *ov = (MutaraWorkspaceOverview *)user_data;
    mutara_paint_surface_card(
        widget,
        cr,
        ov->style,
        ov->inner_w,
        ov->inner_h,
        OV_RADIUS,
        ov->raw_bg,
        ov->blur_bg,
        0.5,
        ov->style == MUTARA_STYLE_GLASS
    );

    double px = (double)MUTARA_GLASS_PAD;
    double py = (double)MUTARA_GLASS_PAD;
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 10",
        "WORKSPACE OVERVIEW",
        px + (double)OV_PAD_X,
        py + 22.0,
        240.0,
        PANGO_ALIGN_LEFT,
        true,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );
    mutara_draw_pango_text(
        cr,
        "Inter 9",
        "Arrows / 1-4 / Click: Switch   |   Esc / Swipe Down: Close",
        px + (double)ov->inner_w - (double)OV_PAD_X - 360.0,
        py + 22.0,
        360.0,
        PANGO_ALIGN_RIGHT,
        true,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );

    int count = ov->ws_info.count < 4 ? ov->ws_info.count : 4;
    for (int i = 0; i < count; i++) {
        GdkRectangle rc;
        get_ov_card_rect(ov, i, &rc);
        bool is_selected = (i == ov->selected_ws);
        bool is_current = (i == ov->ws_info.current);
        bool is_hovered = (i == ov->hovered_ws);

        cairo_save(cr);
        mutara_add_rounded_rect_path(cr, rc.x, rc.y, rc.width, rc.height, 10.0);
        if (is_selected) {
            cairo_set_source_rgba(cr, 24.0 / 255.0, 34.0 / 255.0, 53.0 / 255.0, 0.94);
        } else if (is_hovered) {
            cairo_set_source_rgba(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0, 0.90);
        } else {
            cairo_set_source_rgba(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0, 0.80);
        }
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, is_selected ? 2.0 : 1.0);
        if (is_selected) {
            cairo_set_source_rgb(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0);
        } else {
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.22);
        }
        cairo_stroke(cr);

        /* Card header: Workspace N + Active / Last badge */
        mutara_draw_pango_text(
            cr,
            "Inter SemiBold 10",
            ov->ws_info.names[i],
            (double)rc.x + 12.0,
            (double)rc.y + 16.0,
            (double)rc.width - 78.0,
            PANGO_ALIGN_LEFT,
            true,
            241.0 / 255.0,
            245.0 / 255.0,
            249.0 / 255.0
        );

        if (is_current || (i == ov->previous_ws && ov->previous_ws != ov->ws_info.current)) {
            const char *badge = is_current ? "Active" : "Previous";
            double bx = (double)rc.x + (double)rc.width - 62.0;
            double by = (double)rc.y + 8.0;
            mutara_add_rounded_rect_path(cr, bx, by, 52.0, 16.0, 8.0);
            if (is_current) {
                cairo_set_source_rgba(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0, 0.22);
            } else {
                cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.16);
            }
            cairo_fill(cr);
            mutara_draw_pango_text(
                cr,
                "Inter SemiBold 8",
                badge,
                bx,
                by + 8.0,
                52.0,
                PANGO_ALIGN_CENTER,
                true,
                is_current ? 34.0 / 255.0 : 148.0 / 255.0,
                is_current ? 211.0 / 255.0 : 163.0 / 255.0,
                is_current ? 238.0 / 255.0 : 184.0 / 255.0
            );
        }

        /* Miniature workspace canvas box */
        double box_x = (double)rc.x + 12.0;
        double box_y = (double)rc.y + 32.0;
        double box_w = (double)rc.width - 24.0;
        double box_h = (double)rc.height - 62.0;
        mutara_add_rounded_rect_path(cr, box_x, box_y, box_w, box_h, 6.0);
        cairo_set_source_rgba(cr, 8.0 / 255.0, 12.0 / 255.0, 20.0 / 255.0, 0.85);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgba(cr, 51.0 / 255.0, 65.0 / 255.0, 85.0 / 255.0, 0.65);
        cairo_stroke(cr);

        /* Collect apps on workspace i */
        int ws_app_indices[32];
        int ws_app_cnt = 0;
        for (int k = 0; k < ov->win_count && ws_app_cnt < 32; k++) {
            if (ov->wins[k].desktop == (uint32_t)i || ov->wins[k].desktop == 0xFFFFFFFFU) {
                ws_app_indices[ws_app_cnt++] = k;
            }
        }

        if (ws_app_cnt == 0) {
            mutara_draw_pango_text(
                cr,
                "Inter 9",
                "Empty",
                box_x,
                box_y + box_h * 0.5,
                box_w,
                PANGO_ALIGN_CENTER,
                true,
                100.0 / 255.0,
                116.0 / 255.0,
                139.0 / 255.0
            );
        } else {
            /* Subtle schematic layout boxes behind icons */
            cairo_save(cr);
            mutara_add_rounded_rect_path(cr, box_x + 2.0, box_y + 2.0, box_w - 4.0, box_h - 4.0, 4.0);
            cairo_clip(cr);
            for (int k = ws_app_cnt - 1; k >= 0; k--) {
                const MutaraWindowItem *wi = &ov->wins[ws_app_indices[k]];
                if (wi->w <= 0 || wi->h <= 0 || wi->is_minimized) {
                    continue;
                }
                double sx = box_x + ((double)wi->x / (double)ov->mon_w) * box_w;
                double sy = box_y + ((double)wi->y / (double)ov->mon_h) * box_h;
                double sw = ((double)wi->w / (double)ov->mon_w) * box_w;
                double sh = ((double)wi->h / (double)ov->mon_h) * box_h;
                if (sw < 14.0) {
                    sw = 14.0;
                }
                if (sh < 10.0) {
                    sh = 10.0;
                }
                mutara_add_rounded_rect_path(cr, sx, sy, sw, sh, 3.0);
                cairo_set_source_rgba(cr, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.16);
                cairo_fill_preserve(cr);
                cairo_set_line_width(cr, 1.0);
                cairo_set_source_rgba(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0, 0.35);
                cairo_stroke(cr);
            }
            cairo_restore(cr);

            /* Up to 4 crisp centered app icons inside preview canvas */
            int show_icons = ws_app_cnt < 4 ? ws_app_cnt : 4;
            int icon_sz = 24;
            int icon_gap = 8;
            double row_w = (double)(show_icons * icon_sz + (show_icons - 1) * icon_gap);
            double ix0 = box_x + (box_w - row_w) * 0.5;
            double iy = box_y + (box_h - (double)icon_sz) * 0.5;
            for (int k = 0; k < show_icons; k++) {
                const MutaraWindowItem *wi = &ov->wins[ws_app_indices[k]];
                double ix = ix0 + (double)k * (double)(icon_sz + icon_gap);
                if (wi->icon) {
                    double iw = (double)cairo_image_surface_get_width(wi->icon);
                    double ih = (double)cairo_image_surface_get_height(wi->icon);
                    cairo_save(cr);
                    cairo_translate(cr, ix, iy);
                    if (iw > 0.0 && ih > 0.0) {
                        cairo_scale(cr, (double)icon_sz / iw, (double)icon_sz / ih);
                    }
                    cairo_set_source_surface(cr, wi->icon, 0.0, 0.0);
                    cairo_paint(cr);
                    cairo_restore(cr);
                } else {
                    mutara_add_rounded_rect_path(cr, ix, iy, icon_sz, icon_sz, 5.0);
                    cairo_set_source_rgb(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0);
                    cairo_fill_preserve(cr);
                    cairo_set_line_width(cr, 1.0);
                    cairo_set_source_rgb(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0);
                    cairo_stroke(cr);
                }
            }
        }

        char cnt_lbl[48];
        if (ws_app_cnt == 0) {
            snprintf(cnt_lbl, sizeof(cnt_lbl), "0 Apps Open");
        } else if (ws_app_cnt == 1) {
            snprintf(cnt_lbl, sizeof(cnt_lbl), "1 App Open");
        } else {
            snprintf(cnt_lbl, sizeof(cnt_lbl), "%d Apps Open", ws_app_cnt);
        }
        mutara_draw_pango_text(
            cr,
            "Inter 9",
            cnt_lbl,
            (double)rc.x + 12.0,
            (double)rc.y + (double)rc.height - 14.0,
            (double)rc.width - 24.0,
            PANGO_ALIGN_LEFT,
            true,
            148.0 / 255.0,
            163.0 / 255.0,
            184.0 / 255.0
        );
        cairo_restore(cr);
    }

    char foot[128];
    snprintf(
        foot,
        sizeof(foot),
        "Selected: %s (%s)",
        ov->ws_info.names[ov->selected_ws],
        (ov->style == MUTARA_STYLE_GLASS) ? "Frosted Glass" : "Solid Slate"
    );
    mutara_draw_pango_text(
        cr,
        "Inter Medium 9",
        foot,
        px + (double)OV_PAD_X,
        py + (double)ov->inner_h - 16.0,
        (double)ov->inner_w - (double)OV_PAD_X * 2.0,
        PANGO_ALIGN_LEFT,
        true,
        203.0 / 255.0,
        213.0 / 255.0,
        225.0 / 255.0
    );
    return TRUE;
}

static gboolean on_ov_key_press(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    (void)w;
    MutaraWorkspaceOverview *ov = (MutaraWorkspaceOverview *)user_data;
    if (!ov->is_open) {
        return FALSE;
    }
    switch (ev->keyval) {
        case GDK_KEY_Escape:
            mutara_overview_close(ov, false);
            return TRUE;
        case GDK_KEY_Return:
        case GDK_KEY_KP_Enter:
        case GDK_KEY_space:
            mutara_overview_close(ov, true);
            return TRUE;
        case GDK_KEY_Left:
        case GDK_KEY_Up:
        case GDK_KEY_ISO_Left_Tab:
            mutara_overview_step(ov, -1);
            return TRUE;
        case GDK_KEY_Right:
        case GDK_KEY_Down:
        case GDK_KEY_Tab:
            mutara_overview_step(ov, +1);
            return TRUE;
        case GDK_KEY_1:
        case GDK_KEY_KP_1:
            ov->selected_ws = 0;
            mutara_overview_close(ov, true);
            return TRUE;
        case GDK_KEY_2:
        case GDK_KEY_KP_2:
            if (ov->ws_info.count >= 2) {
                ov->selected_ws = 1;
            }
            mutara_overview_close(ov, true);
            return TRUE;
        case GDK_KEY_3:
        case GDK_KEY_KP_3:
            if (ov->ws_info.count >= 3) {
                ov->selected_ws = 2;
            }
            mutara_overview_close(ov, true);
            return TRUE;
        case GDK_KEY_4:
        case GDK_KEY_KP_4:
            if (ov->ws_info.count >= 4) {
                ov->selected_ws = 3;
            }
            mutara_overview_close(ov, true);
            return TRUE;
        default:
            return TRUE;
    }
}

static gboolean on_ov_button_press(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraWorkspaceOverview *ov = (MutaraWorkspaceOverview *)user_data;
    if (!ov->is_open) {
        return FALSE;
    }
    if (!point_inside_ov_box(ov, ev->x, ev->y)) {
        mutara_overview_close(ov, false);
        return TRUE;
    }
    int hit = hit_test_ov_card(ov, ev->x, ev->y);
    if (ev->button == 1 && hit >= 0) {
        ov->selected_ws = hit;
        mutara_overview_close(ov, true);
    }
    return TRUE;
}

static gboolean on_ov_motion(GtkWidget *w, GdkEventMotion *ev, gpointer user_data) {
    (void)w;
    MutaraWorkspaceOverview *ov = (MutaraWorkspaceOverview *)user_data;
    if (!ov->is_open) {
        return FALSE;
    }
    int hit = hit_test_ov_card(ov, ev->x, ev->y);
    if (hit != ov->hovered_ws) {
        ov->hovered_ws = hit;
        gtk_widget_queue_draw(ov->win);
    }
    return TRUE;
}

MutaraWorkspaceOverview *mutara_overview_create(
    MutaraOverviewSwitchCb switch_cb,
    void *user_data
) {
    MutaraWorkspaceOverview *ov = calloc(1, sizeof(*ov));
    if (!ov) {
        return NULL;
    }
    ov->switch_cb = switch_cb;
    ov->user_data = user_data;
    ov->hovered_ws = -1;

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
        GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK | GDK_KEY_PRESS_MASK | GDK_LEAVE_NOTIFY_MASK
    );

    g_signal_connect(win, "draw", G_CALLBACK(on_ov_draw), ov);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_ov_key_press), ov);
    g_signal_connect(win, "button-press-event", G_CALLBACK(on_ov_button_press), ov);
    g_signal_connect(win, "motion-notify-event", G_CALLBACK(on_ov_motion), ov);

    ov->win = win;
    return ov;
}

void mutara_overview_destroy(MutaraWorkspaceOverview *ov) {
    if (!ov) {
        return;
    }
    mutara_overview_close(ov, false);
    if (ov->raw_bg) {
        cairo_surface_destroy(ov->raw_bg);
    }
    if (ov->blur_bg) {
        cairo_surface_destroy(ov->blur_bg);
    }
    if (ov->win) {
        gtk_widget_destroy(ov->win);
    }
    free(ov);
}

bool mutara_overview_is_open(const MutaraWorkspaceOverview *ov) {
    return ov && ov->is_open;
}

void mutara_overview_open(
    MutaraWorkspaceOverview *ov,
    Display *xdpy,
    MutaraVisualStyle style,
    int previous_ws,
    bool preview_mode
) {
    if (!ov) {
        return;
    }
    ov->xdpy = xdpy ? xdpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    ov->style = style;
    ov->preview_mode = preview_mode;
    ov->previous_ws = previous_ws;
    ov->hovered_ws = -1;

    mutara_x11_free_window_items(ov->wins, ov->win_count);
    ov->win_count = 0;

    if (!mutara_x11_query_workspaces(ov->xdpy, &ov->ws_info)) {
        ov->ws_info.count = 4;
        ov->ws_info.current = 0;
        for (int i = 0; i < 4; i++) {
            snprintf(ov->ws_info.names[i], sizeof(ov->ws_info.names[i]), "Workspace %d", i + 1);
        }
    }
    ov->selected_ws = ov->ws_info.current;
    ov->win_count = mutara_x11_query_windows(ov->xdpy, -1, ov->wins, 64, true);

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    compute_overview_layout(ov, mon.width, mon.height);

    int total_w = ov->inner_w + MUTARA_GLASS_PAD * 2;
    int total_h = ov->inner_h + MUTARA_GLASS_PAD * 2;
    int wx = mon.x + (mon.width - total_w) / 2;
    int wy = mon.y + (mon.height - total_h) / 2;

    if (ov->style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(), wx, wy, total_w, total_h, &ov->raw_bg, &ov->blur_bg
        );
    } else {
        if (ov->raw_bg) {
            cairo_surface_destroy(ov->raw_bg);
            ov->raw_bg = NULL;
        }
        if (ov->blur_bg) {
            cairo_surface_destroy(ov->blur_bg);
            ov->blur_bg = NULL;
        }
    }

    gtk_widget_set_size_request(ov->win, total_w, total_h);
    gtk_window_resize(GTK_WINDOW(ov->win), total_w, total_h);
    gtk_window_move(GTK_WINDOW(ov->win), wx, wy);
    ov->is_open = true;
    gtk_widget_show_all(ov->win);
    mutara_apply_rounded_window_shape(ov->win, ov->inner_w, ov->inner_h, OV_RADIUS);
    GdkDisplay *disp = gtk_widget_get_display(ov->win);
    GdkWindow *gw = gtk_widget_get_window(ov->win);
    if (gw) {
        gdk_window_move(gw, wx, wy);
        gdk_window_raise(gw);
    }
    gtk_window_present_with_time(GTK_WINDOW(ov->win), GDK_CURRENT_TIME);
    gtk_widget_grab_focus(ov->win);
    if (disp) {
        gdk_display_sync(disp);
    }
    if (ov->xdpy) {
        XSync(ov->xdpy, False);
    }

    if (!preview_mode && disp && gw) {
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
    gtk_widget_queue_draw(ov->win);
}

void mutara_overview_step(MutaraWorkspaceOverview *ov, int delta) {
    if (!ov || !ov->is_open) {
        return;
    }
    int count = ov->ws_info.count < 4 ? ov->ws_info.count : 4;
    ov->selected_ws = mutara_workspace_cycle(ov->selected_ws, count, delta);
    gtk_widget_queue_draw(ov->win);
}

void mutara_overview_close(MutaraWorkspaceOverview *ov, bool commit) {
    if (!ov) {
        return;
    }
    bool was_open = ov->is_open;
    int target = ov->selected_ws;
    int cur = ov->ws_info.current;
    ov->is_open = false;
    ov->hovered_ws = -1;

    if (was_open && !ov->preview_mode) {
        release_ov_grabs(ov);
    }
    if (ov->win && gtk_widget_get_visible(ov->win)) {
        gtk_widget_hide(ov->win);
    }
    mutara_x11_free_window_items(ov->wins, ov->win_count);
    ov->win_count = 0;

    if (was_open && commit && target >= 0 && target != cur && ov->xdpy) {
        if (ov->switch_cb) {
            ov->switch_cb(target, ov->user_data);
        } else {
            mutara_x11_switch_workspace(ov->xdpy, target);
        }
    }
}

void mutara_overview_populate_preview_mock(
    MutaraWorkspaceOverview *ov,
    MutaraVisualStyle style
) {
    if (!ov) {
        return;
    }
    ov->style = style;
    ov->preview_mode = true;
    ov->ws_info.count = 4;
    ov->ws_info.current = 0;
    ov->previous_ws = 2;
    ov->selected_ws = 1;
    for (int i = 0; i < 4; i++) {
        snprintf(ov->ws_info.names[i], sizeof(ov->ws_info.names[i]), "Workspace %d", i + 1);
    }

    mutara_x11_free_window_items(ov->wins, ov->win_count);
    memset(ov->wins, 0, sizeof(ov->wins));
    ov->win_count = 4;

    const char *names[4] = {"firefox", "code", "system-file-manager", "utilities-terminal"};
    uint32_t desks[4] = {0, 0, 1, 2};
    for (int i = 0; i < 4; i++) {
        ov->wins[i].xid = (Window)(100 + i);
        ov->wins[i].desktop = desks[i];
        ov->wins[i].x = 80 + i * 180;
        ov->wins[i].y = 70 + i * 60;
        ov->wins[i].w = 680;
        ov->wins[i].h = 440;
        GtkIconTheme *th = gtk_icon_theme_get_default();
        if (th) {
            GdkPixbuf *pb = gtk_icon_theme_load_icon(th, names[i], 24, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
            if (!pb) {
                pb = gtk_icon_theme_load_icon(th, "application-x-executable", 24, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
            }
            if (pb) {
                ov->wins[i].icon = gdk_cairo_surface_create_from_pixbuf(pb, 1, NULL);
                g_object_unref(pb);
            }
        }
    }

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    compute_overview_layout(ov, mon.width, mon.height);
    int total_w = ov->inner_w + MUTARA_GLASS_PAD * 2;
    int total_h = ov->inner_h + MUTARA_GLASS_PAD * 2;
    int wx = mon.x + (mon.width - total_w) / 2;
    int wy = mon.y + (mon.height - total_h) / 2;

    if (ov->style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(), wx, wy, total_w, total_h, &ov->raw_bg, &ov->blur_bg
        );
    } else {
        if (ov->raw_bg) {
            cairo_surface_destroy(ov->raw_bg);
            ov->raw_bg = NULL;
        }
        if (ov->blur_bg) {
            cairo_surface_destroy(ov->blur_bg);
            ov->blur_bg = NULL;
        }
    }
    gtk_widget_set_size_request(ov->win, total_w, total_h);
    gtk_window_resize(GTK_WINDOW(ov->win), total_w, total_h);
    gtk_window_move(GTK_WINDOW(ov->win), wx, wy);
    ov->is_open = true;
    gtk_widget_show_all(ov->win);
    mutara_apply_rounded_window_shape(ov->win, ov->inner_w, ov->inner_h, OV_RADIUS);
    if (gtk_widget_get_window(ov->win)) {
        gdk_window_move(gtk_widget_get_window(ov->win), wx, wy);
        gdk_window_raise(gtk_widget_get_window(ov->win));
    }
    gtk_widget_queue_draw(ov->win);
}

GtkWidget *mutara_overview_widget(MutaraWorkspaceOverview *ov) {
    return ov ? ov->win : NULL;
}

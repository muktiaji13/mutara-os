/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "launchpad.h"
#include "launchpad_core.h"
#include "x11_windows.h"

#include <cairo.h>
#include <ctype.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LP_COLS 6
#define LP_ROWS 4
#define LP_PAGE_SIZE (LP_COLS * LP_ROWS)
#define LP_MAX_APPS 256
#define LP_RADIUS 20.0
#define LP_ICON_PX 48

typedef struct {
    char id[128];
    char name[128];
    char generic_name[128];
    char keywords[256];
    char exec_cmd[512];
    bool terminal;
    MutaraLaunchpadCategory category;
    cairo_surface_t *icon_surf;
    GAppInfo *app_info;
} LaunchpadAppItem;

struct MutaraLaunchpad {
    GtkWidget *win;
    bool is_open;
    bool preview_mode;
    bool super_tap_armed;
    bool apps_loaded;
    time_t apps_sys_mtime;
    time_t apps_usr_mtime;
    MutaraVisualStyle style;

    LaunchpadAppItem apps[LP_MAX_APPS];
    int app_count;
    int filtered[LP_MAX_APPS];
    int filtered_count;

    char query[128];
    size_t query_len;
    MutaraLaunchpadCategory active_cat;
    int hovered_cat;

    int current_page;
    int total_pages;
    int selected_slot; /* 0..page_count-1 on current page */
    int hovered_slot;
    bool clear_hovered;

    int card_w;
    int card_h;
    GdkRectangle search_rc;
    GdkRectangle clear_rc;
    GdkRectangle cat_rcs[MUTARA_LP_CAT_COUNT];
    GdkRectangle grid_rc;

    cairo_surface_t *raw_bg;
    cairo_surface_t *blur_bg;
};

static void free_launchpad_apps(MutaraLaunchpad *lp) {
    for (int i = 0; i < lp->app_count; i++) {
        if (lp->apps[i].icon_surf) {
            cairo_surface_destroy(lp->apps[i].icon_surf);
            lp->apps[i].icon_surf = NULL;
        }
        if (lp->apps[i].app_info) {
            g_object_unref(lp->apps[i].app_info);
            lp->apps[i].app_info = NULL;
        }
    }
    lp->app_count = 0;
    lp->filtered_count = 0;
}

static cairo_surface_t *render_fallback_app_badge(const char *app_name, int idx) {
    cairo_surface_t *surf =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, LP_ICON_PX, LP_ICON_PX);
    cairo_t *cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    mutara_add_rounded_rect_path(cr, 3.0, 3.0, 42.0, 42.0, 11.0);
    cairo_set_source_rgb(cr, 24.0 / 255.0, 34.0 / 255.0, 53.0 / 255.0);
    cairo_fill_preserve(cr);
    if ((idx % 2) == 0) {
        cairo_set_source_rgba(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0, 0.72);
    } else {
        cairo_set_source_rgba(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0, 0.72);
    }
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);

    char initial[4] = "A";
    if (app_name && app_name[0] != '\0') {
        for (const char *p = app_name; *p; p++) {
            if (isalnum((unsigned char)*p)) {
                initial[0] = (char)toupper((unsigned char)*p);
                initial[1] = '\0';
                break;
            }
        }
    }
    mutara_draw_pango_text(
        cr,
        "Inter Bold 15",
        initial,
        6.0,
        24.0,
        36.0,
        PANGO_ALIGN_CENTER,
        true,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );
    cairo_destroy(cr);
    return surf;
}

static cairo_surface_t *pixbuf_to_icon_surface(GdkPixbuf *pb) {
    if (!pb) {
        return NULL;
    }
    GdkPixbuf *scaled = pb;
    if (gdk_pixbuf_get_width(pb) != LP_ICON_PX || gdk_pixbuf_get_height(pb) != LP_ICON_PX) {
        scaled = gdk_pixbuf_scale_simple(pb, LP_ICON_PX, LP_ICON_PX, GDK_INTERP_BILINEAR);
    }
    cairo_surface_t *surf =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, LP_ICON_PX, LP_ICON_PX);
    cairo_t *cr = cairo_create(surf);
    gdk_cairo_set_source_pixbuf(cr, scaled ? scaled : pb, 0.0, 0.0);
    cairo_paint(cr);
    cairo_destroy(cr);
    if (scaled && scaled != pb) {
        g_object_unref(scaled);
    }
    return surf;
}

static cairo_surface_t *load_app_icon_surface(
    GtkIconTheme *theme,
    GIcon *gicon,
    const char *icon_name,
    const char *app_name,
    int idx
) {
    GtkIconInfo *info = NULL;
    if (theme && gicon) {
        info = gtk_icon_theme_lookup_by_gicon(
            theme, gicon, LP_ICON_PX, GTK_ICON_LOOKUP_FORCE_SIZE
        );
    }
    if (!info && theme && icon_name && icon_name[0] != '\0') {
        if (icon_name[0] == '/' && access(icon_name, R_OK) == 0) {
            GdkPixbuf *pb =
                gdk_pixbuf_new_from_file_at_scale(icon_name, LP_ICON_PX, LP_ICON_PX, TRUE, NULL);
            if (pb) {
                cairo_surface_t *s = pixbuf_to_icon_surface(pb);
                g_object_unref(pb);
                return s;
            }
        }
        info = gtk_icon_theme_lookup_icon(
            theme, icon_name, LP_ICON_PX, GTK_ICON_LOOKUP_FORCE_SIZE
        );
    }
    if (info) {
        GdkPixbuf *pb = gtk_icon_info_load_icon(info, NULL);
        g_object_unref(info);
        if (pb) {
            cairo_surface_t *s = pixbuf_to_icon_surface(pb);
            g_object_unref(pb);
            if (s) {
                return s;
            }
        }
    }
    return render_fallback_app_badge(app_name, idx);
}

static int cmp_launchpad_items(const void *a, const void *b) {
    const LaunchpadAppItem *ia = (const LaunchpadAppItem *)a;
    const LaunchpadAppItem *ib = (const LaunchpadAppItem *)b;
    return strcasecmp(ia->name, ib->name);
}

static void rebuild_filtered_list(MutaraLaunchpad *lp) {
    lp->filtered_count = 0;
    for (int i = 0; i < lp->app_count; i++) {
        if (mutara_launchpad_entry_matches(
                lp->apps[i].name,
                lp->apps[i].generic_name,
                lp->apps[i].keywords,
                lp->apps[i].category,
                lp->active_cat,
                lp->query
            )) {
            lp->filtered[lp->filtered_count++] = i;
        }
    }
    int page = 0, total_pages = 1, start = 0, count = 0;
    mutara_launchpad_paginate(
        lp->filtered_count, LP_PAGE_SIZE, lp->current_page, &page, &total_pages, &start, &count
    );
    lp->current_page = page;
    lp->total_pages = total_pages;
    if (count <= 0) {
        lp->selected_slot = -1;
    } else if (lp->selected_slot < 0) {
        lp->selected_slot = 0;
    } else if (lp->selected_slot >= count) {
        lp->selected_slot = count - 1;
    }
    lp->hovered_slot = -1;
}

static bool has_app_id(const MutaraLaunchpad *lp, const char *id) {
    for (int i = 0; i < lp->app_count; i++) {
        if (strcmp(lp->apps[i].id, id) == 0) {
            return true;
        }
    }
    return false;
}

static void reload_system_apps(MutaraLaunchpad *lp) {
    free_launchpad_apps(lp);
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    GList *all = g_app_info_get_all();
    for (GList *it = all; it != NULL; it = it->next) {
        GAppInfo *info = G_APP_INFO(it->data);
        if (!info) {
            continue;
        }
        const char *id = g_app_info_get_id(info);
        if (!mutara_launchpad_should_include_id(id, g_app_info_should_show(info))) {
            continue;
        }
        if (lp->app_count >= LP_MAX_APPS || has_app_id(lp, id)) {
            continue;
        }
        const char *disp_name = g_app_info_get_display_name(info);
        if (!disp_name || disp_name[0] == '\0') {
            disp_name = g_app_info_get_name(info);
        }
        if (!disp_name || disp_name[0] == '\0') {
            continue;
        }
        const char *cmd_raw = g_app_info_get_commandline(info);
        char clean_cmd[512] = {0};
        if (cmd_raw && !mutara_launchpad_strip_exec_codes(cmd_raw, clean_cmd, sizeof(clean_cmd))) {
            clean_cmd[0] = '\0';
        }

        LaunchpadAppItem *dst = &lp->apps[lp->app_count];
        memset(dst, 0, sizeof(*dst));
        snprintf(dst->id, sizeof(dst->id), "%s", id);
        snprintf(dst->name, sizeof(dst->name), "%s", disp_name);
        snprintf(dst->exec_cmd, sizeof(dst->exec_cmd), "%s", clean_cmd);
        dst->category = MUTARA_LP_CAT_UTILITIES;

        if (G_IS_DESKTOP_APP_INFO(info)) {
            GDesktopAppInfo *dinfo = G_DESKTOP_APP_INFO(info);
            const char *gen = g_desktop_app_info_get_generic_name(dinfo);
            if (gen) {
                snprintf(dst->generic_name, sizeof(dst->generic_name), "%s", gen);
            }
            const char *cats = g_desktop_app_info_get_categories(dinfo);
            dst->category = mutara_launchpad_classify_categories(cats);
            dst->terminal = g_desktop_app_info_get_boolean(dinfo, "Terminal");
            const char *const *kws = g_desktop_app_info_get_keywords(dinfo);
            if (kws) {
                size_t off = 0;
                for (int k = 0; kws[k] != NULL && off + 2 < sizeof(dst->keywords); k++) {
                    int wn = snprintf(
                        dst->keywords + off, sizeof(dst->keywords) - off, "%s;", kws[k]
                    );
                    if (wn > 0) {
                        off += (size_t)wn;
                    }
                }
            }
        }

        dst->icon_surf = load_app_icon_surface(
            theme, g_app_info_get_icon(info), NULL, dst->name, lp->app_count
        );
        dst->app_info = G_APP_INFO(g_object_ref(info));
        lp->app_count++;
    }
    g_list_free_full(all, g_object_unref);

    if (lp->app_count > 1) {
        qsort(lp->apps, (size_t)lp->app_count, sizeof(lp->apps[0]), cmp_launchpad_items);
    }
    rebuild_filtered_list(lp);
}

static void compute_launchpad_layout(MutaraLaunchpad *lp, int mon_w, int mon_h) {
    int cw = (mon_w >= 1200) ? 920 : (mon_w - 64);
    if (cw < 680) {
        cw = 680;
    }
    int ch = (mon_h >= 700) ? 560 : (mon_h - 56);
    if (ch < 460) {
        ch = 460;
    }
    lp->card_w = cw;
    lp->card_h = ch;

    int sw = 340;
    lp->search_rc.x = MUTARA_GLASS_PAD + (cw - sw) / 2;
    lp->search_rc.y = MUTARA_GLASS_PAD + 20;
    lp->search_rc.width = sw;
    lp->search_rc.height = 36;

    lp->clear_rc.x = lp->search_rc.x + lp->search_rc.width - 30;
    lp->clear_rc.y = lp->search_rc.y + 6;
    lp->clear_rc.width = 24;
    lp->clear_rc.height = 24;

    static const int cat_widths[MUTARA_LP_CAT_COUNT] = {54, 76, 108, 80, 78, 68};
    int gap = 8;
    int total_cat_w = -gap;
    for (int i = 0; i < MUTARA_LP_CAT_COUNT; i++) {
        total_cat_w += cat_widths[i] + gap;
    }
    int cx = MUTARA_GLASS_PAD + (cw - total_cat_w) / 2;
    int cy = MUTARA_GLASS_PAD + 68;
    for (int i = 0; i < MUTARA_LP_CAT_COUNT; i++) {
        lp->cat_rcs[i].x = cx;
        lp->cat_rcs[i].y = cy;
        lp->cat_rcs[i].width = cat_widths[i];
        lp->cat_rcs[i].height = 28;
        cx += cat_widths[i] + gap;
    }

    lp->grid_rc.x = MUTARA_GLASS_PAD + 36;
    lp->grid_rc.y = MUTARA_GLASS_PAD + 110;
    lp->grid_rc.width = cw - 72;
    lp->grid_rc.height = ch - 156;
}

static void get_slot_rect(const MutaraLaunchpad *lp, int slot, GdkRectangle *out) {
    int col = slot % LP_COLS;
    int row = slot / LP_COLS;
    int cell_w = lp->grid_rc.width / LP_COLS;
    int cell_h = lp->grid_rc.height / LP_ROWS;
    out->x = lp->grid_rc.x + col * cell_w + 6;
    out->y = lp->grid_rc.y + row * cell_h + 4;
    out->width = cell_w - 12;
    out->height = cell_h - 8;
}

static int current_page_item_count(const MutaraLaunchpad *lp, int *out_start) {
    int page = 0, total = 1, start = 0, count = 0;
    mutara_launchpad_paginate(
        lp->filtered_count, LP_PAGE_SIZE, lp->current_page, &page, &total, &start, &count
    );
    if (out_start) {
        *out_start = start;
    }
    return count;
}

static int hit_test_slot(const MutaraLaunchpad *lp, double ex, double ey) {
    int count = current_page_item_count(lp, NULL);
    for (int s = 0; s < count; s++) {
        GdkRectangle rc;
        get_slot_rect(lp, s, &rc);
        if (ex >= rc.x && ex <= rc.x + rc.width && ey >= rc.y && ey <= rc.y + rc.height) {
            return s;
        }
    }
    return -1;
}

static int hit_test_category(const MutaraLaunchpad *lp, double ex, double ey) {
    for (int i = 0; i < MUTARA_LP_CAT_COUNT; i++) {
        const GdkRectangle *rc = &lp->cat_rcs[i];
        if (ex >= rc->x && ex <= rc->x + rc->width && ey >= rc->y && ey <= rc->y + rc->height) {
            return i;
        }
    }
    return -1;
}

static int hit_test_page_dot(const MutaraLaunchpad *lp, double ex, double ey) {
    if (lp->total_pages <= 1) {
        return -1;
    }
    int dots = lp->total_pages > 12 ? 12 : lp->total_pages;
    double dots_w = (double)dots * 14.0;
    double x0 = (double)MUTARA_GLASS_PAD + ((double)lp->card_w - dots_w) * 0.5;
    double cy = (double)MUTARA_GLASS_PAD + (double)lp->card_h - 22.0;
    if (fabs(ey - cy) > 12.0) {
        return -1;
    }
    for (int i = 0; i < dots; i++) {
        double dx = x0 + (double)i * 14.0 + 7.0;
        if (fabs(ex - dx) <= 7.0) {
            return i;
        }
    }
    return -1;
}

static void release_lp_grabs(MutaraLaunchpad *lp) {
    if (!lp || !lp->win) {
        return;
    }
    GdkDisplay *disp = gtk_widget_get_display(lp->win);
    GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
    if (seat) {
        gdk_seat_ungrab(seat);
    }
}

static void launch_selected_slot(MutaraLaunchpad *lp, int slot) {
    int start = 0;
    int count = current_page_item_count(lp, &start);
    if (slot < 0 || slot >= count) {
        return;
    }
    int app_idx = lp->filtered[start + slot];
    if (app_idx < 0 || app_idx >= lp->app_count) {
        return;
    }
    LaunchpadAppItem *item = &lp->apps[app_idx];
    mutara_launchpad_close(lp);

    if (item->app_info && !item->terminal) {
        GError *err = NULL;
        if (g_app_info_launch(item->app_info, NULL, NULL, &err)) {
            return;
        }
        if (err) {
            g_error_free(err);
        }
    }
    if (item->exec_cmd[0] != '\0') {
        gint argcp = 0;
        gchar **argvp = NULL;
        if (g_shell_parse_argv(item->exec_cmd, &argcp, &argvp, NULL) && argcp > 0) {
            if (item->terminal) {
                gchar **term_argv = g_new0(gchar *, (gsize)argcp + 3);
                term_argv[0] = g_strdup("kitty");
                term_argv[1] = g_strdup("-e");
                for (int i = 0; i < argcp; i++) {
                    term_argv[i + 2] = g_strdup(argvp[i]);
                }
                (void)g_spawn_async(
                    g_get_home_dir(),
                    term_argv,
                    NULL,
                    G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                    NULL,
                    NULL,
                    NULL,
                    NULL
                );
                g_strfreev(term_argv);
            } else {
                (void)g_spawn_async(
                    g_get_home_dir(),
                    argvp,
                    NULL,
                    G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                    NULL,
                    NULL,
                    NULL,
                    NULL
                );
            }
            g_strfreev(argvp);
        }
    }
}

static void draw_search_lens_icon(cairo_t *cr, double cx, double cy) {
    cairo_save(cr);
    cairo_set_source_rgb(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0);
    cairo_set_line_width(cr, 1.6);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_arc(cr, cx - 1.5, cy - 1.5, 4.8, 0.0, 2.0 * M_PI);
    cairo_stroke(cr);
    cairo_move_to(cr, cx + 2.2, cy + 2.2);
    cairo_line_to(cr, cx + 5.8, cy + 5.8);
    cairo_stroke(cr);
    cairo_restore(cr);
}

static gboolean on_lp_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraLaunchpad *lp = (MutaraLaunchpad *)user_data;
    mutara_paint_surface_card(
        widget,
        cr,
        lp->style,
        lp->card_w,
        lp->card_h,
        LP_RADIUS,
        lp->raw_bg,
        lp->blur_bg,
        0.5,
        lp->style == MUTARA_STYLE_GLASS
    );

    /* 1. Top Search Capsule */
    mutara_add_rounded_rect_path(
        cr,
        (double)lp->search_rc.x,
        (double)lp->search_rc.y,
        (double)lp->search_rc.width,
        (double)lp->search_rc.height,
        18.0
    );
    if (lp->style == MUTARA_STYLE_GLASS) {
        cairo_set_source_rgba(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0, 0.62);
    } else {
        cairo_set_source_rgba(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0, 0.96);
    }
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.2);
    cairo_set_source_rgba(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0, 0.68);
    cairo_stroke(cr);

    double s_cy = (double)lp->search_rc.y + (double)lp->search_rc.height * 0.5;
    draw_search_lens_icon(cr, (double)lp->search_rc.x + 18.0, s_cy);

    if (lp->query_len == 0) {
        mutara_draw_pango_text(
            cr,
            "Inter 10",
            "Search applications...",
            (double)lp->search_rc.x + 34.0,
            s_cy,
            (double)lp->search_rc.width - 52.0,
            PANGO_ALIGN_LEFT,
            true,
            148.0 / 255.0,
            163.0 / 255.0,
            184.0 / 255.0
        );
    } else {
        mutara_draw_pango_text(
            cr,
            "Inter Medium 10",
            lp->query,
            (double)lp->search_rc.x + 34.0,
            s_cy,
            (double)lp->search_rc.width - 68.0,
            PANGO_ALIGN_LEFT,
            true,
            241.0 / 255.0,
            245.0 / 255.0,
            249.0 / 255.0
        );
        double clr_cx = (double)lp->clear_rc.x + 12.0;
        double clr_cy = (double)lp->clear_rc.y + 12.0;
        if (lp->clear_hovered) {
            cairo_set_source_rgba(cr, 51.0 / 255.0, 65.0 / 255.0, 85.0 / 255.0, 0.85);
            cairo_arc(cr, clr_cx, clr_cy, 9.0, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        }
        cairo_set_source_rgb(cr, 203.0 / 255.0, 213.0 / 255.0, 225.0 / 255.0);
        cairo_set_line_width(cr, 1.5);
        cairo_move_to(cr, clr_cx - 3.5, clr_cy - 3.5);
        cairo_line_to(cr, clr_cx + 3.5, clr_cy + 3.5);
        cairo_move_to(cr, clr_cx + 3.5, clr_cy - 3.5);
        cairo_line_to(cr, clr_cx - 3.5, clr_cy + 3.5);
        cairo_stroke(cr);
    }

    /* 2. Category Filter Pills */
    for (int i = 0; i < MUTARA_LP_CAT_COUNT; i++) {
        const GdkRectangle *rc = &lp->cat_rcs[i];
        bool active = ((int)lp->active_cat == i);
        bool hovered = (lp->hovered_cat == i);
        mutara_add_rounded_rect_path(
            cr, (double)rc->x, (double)rc->y, (double)rc->width, (double)rc->height, 14.0
        );
        if (active) {
            cairo_set_source_rgba(cr, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.92);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 96.0 / 255.0, 165.0 / 255.0, 250.0 / 255.0, 0.95);
        } else if (hovered) {
            cairo_set_source_rgba(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0, 0.82);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.55);
        } else {
            cairo_set_source_rgba(cr, 24.0 / 255.0, 34.0 / 255.0, 53.0 / 255.0, 0.56);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 51.0 / 255.0, 65.0 / 255.0, 85.0 / 255.0, 0.72);
        }
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);

        mutara_draw_pango_text(
            cr,
            active ? "Inter SemiBold 9.5" : "Inter Medium 9.5",
            mutara_launchpad_category_label((MutaraLaunchpadCategory)i),
            (double)rc->x + 4.0,
            (double)rc->y + (double)rc->height * 0.5,
            (double)rc->width - 8.0,
            PANGO_ALIGN_CENTER,
            true,
            active ? 248.0 / 255.0 : 148.0 / 255.0,
            active ? 250.0 / 255.0 : 163.0 / 255.0,
            active ? 252.0 / 255.0 : 184.0 / 255.0
        );
    }

    /* 3. 6 x 4 Application Grid */
    int start = 0;
    int page_count = current_page_item_count(lp, &start);
    if (page_count == 0) {
        mutara_draw_pango_text(
            cr,
            "Inter Medium 11",
            "No matching applications found",
            (double)lp->grid_rc.x,
            (double)lp->grid_rc.y + (double)lp->grid_rc.height * 0.45,
            (double)lp->grid_rc.width,
            PANGO_ALIGN_CENTER,
            true,
            148.0 / 255.0,
            163.0 / 255.0,
            184.0 / 255.0
        );
    } else {
        for (int s = 0; s < page_count; s++) {
            int app_idx = lp->filtered[start + s];
            const LaunchpadAppItem *item = &lp->apps[app_idx];
            GdkRectangle rc;
            get_slot_rect(lp, s, &rc);

            bool sel = (s == lp->selected_slot);
            bool hov = (s == lp->hovered_slot);
            if (sel || hov) {
                mutara_add_rounded_rect_path(
                    cr, (double)rc.x, (double)rc.y, (double)rc.width, (double)rc.height, 12.0
                );
                if (sel) {
                    cairo_set_source_rgba(cr, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0, 0.24);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0, 0.85);
                    cairo_set_line_width(cr, 1.3);
                    cairo_stroke(cr);
                } else {
                    cairo_set_source_rgba(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0, 0.58);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.36);
                    cairo_set_line_width(cr, 1.0);
                    cairo_stroke(cr);
                }
            }

            if (item->icon_surf) {
                double ix = (double)rc.x + ((double)rc.width - (double)LP_ICON_PX) * 0.5;
                double iy = (double)rc.y + 10.0;
                cairo_set_source_surface(cr, item->icon_surf, floor(ix), floor(iy));
                cairo_paint(cr);
            }

            mutara_draw_pango_text(
                cr,
                sel ? "Inter SemiBold 9.5" : "Inter Medium 9.5",
                item->name,
                (double)rc.x + 6.0,
                (double)rc.y + 10.0 + (double)LP_ICON_PX + 16.0,
                (double)rc.width - 12.0,
                PANGO_ALIGN_CENTER,
                true,
                241.0 / 255.0,
                245.0 / 255.0,
                249.0 / 255.0
            );
        }
    }

    /* 4. Footer: Page Dots + Metadata */
    double footer_y = (double)MUTARA_GLASS_PAD + (double)lp->card_h - 22.0;
    int dots = lp->total_pages < 1 ? 1 : (lp->total_pages > 12 ? 12 : lp->total_pages);
    double dots_w = (double)dots * 14.0;
    double dot_x0 = (double)MUTARA_GLASS_PAD + ((double)lp->card_w - dots_w) * 0.5;
    for (int i = 0; i < dots; i++) {
        double dx = dot_x0 + (double)i * 14.0 + 7.0;
        if (i == lp->current_page) {
            cairo_set_source_rgba(cr, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.32);
            cairo_arc(cr, dx, footer_y, 5.5, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
            cairo_set_source_rgb(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
            cairo_arc(cr, dx, footer_y, 3.6, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        } else {
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.36);
            cairo_arc(cr, dx, footer_y, 3.0, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        }
    }

    mutara_draw_pango_text(
        cr,
        "Inter 9",
        "Type to search  |  Arrows + Enter: Launch  |  Esc: Close",
        (double)MUTARA_GLASS_PAD + 28.0,
        footer_y,
        320.0,
        PANGO_ALIGN_LEFT,
        true,
        100.0 / 255.0,
        116.0 / 255.0,
        139.0 / 255.0
    );

    char count_lbl[64];
    snprintf(
        count_lbl,
        sizeof(count_lbl),
        "%d apps  |  Page %d / %d",
        lp->filtered_count,
        lp->current_page + 1,
        lp->total_pages
    );
    mutara_draw_pango_text(
        cr,
        "Inter 9",
        count_lbl,
        (double)MUTARA_GLASS_PAD + (double)lp->card_w - 228.0,
        footer_y,
        200.0,
        PANGO_ALIGN_RIGHT,
        true,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );

    return TRUE;
}

static bool point_inside_card(const MutaraLaunchpad *lp, double ex, double ey) {
    return ex >= MUTARA_GLASS_PAD && ex <= MUTARA_GLASS_PAD + lp->card_w &&
           ey >= MUTARA_GLASS_PAD && ey <= MUTARA_GLASS_PAD + lp->card_h;
}

static gboolean on_lp_button_press(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraLaunchpad *lp = (MutaraLaunchpad *)user_data;
    if (!lp->is_open) {
        return FALSE;
    }
    lp->super_tap_armed = false;
    if (!point_inside_card(lp, ev->x, ev->y)) {
        mutara_launchpad_close(lp);
        return TRUE;
    }
    if (ev->button != 1) {
        return TRUE;
    }

    if (lp->query_len > 0 && ev->x >= lp->clear_rc.x &&
        ev->x <= lp->clear_rc.x + lp->clear_rc.width && ev->y >= lp->clear_rc.y &&
        ev->y <= lp->clear_rc.y + lp->clear_rc.height) {
        lp->query[0] = '\0';
        lp->query_len = 0;
        lp->current_page = 0;
        lp->selected_slot = 0;
        rebuild_filtered_list(lp);
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }

    int cat_hit = hit_test_category(lp, ev->x, ev->y);
    if (cat_hit >= 0) {
        lp->active_cat = (MutaraLaunchpadCategory)cat_hit;
        lp->current_page = 0;
        lp->selected_slot = 0;
        rebuild_filtered_list(lp);
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }

    int dot_hit = hit_test_page_dot(lp, ev->x, ev->y);
    if (dot_hit >= 0 && dot_hit != lp->current_page) {
        lp->current_page = dot_hit;
        lp->selected_slot = 0;
        rebuild_filtered_list(lp);
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }

    int slot_hit = hit_test_slot(lp, ev->x, ev->y);
    if (slot_hit >= 0) {
        lp->selected_slot = slot_hit;
        launch_selected_slot(lp, slot_hit);
        return TRUE;
    }
    return TRUE;
}

static gboolean on_lp_motion(GtkWidget *w, GdkEventMotion *ev, gpointer user_data) {
    (void)w;
    MutaraLaunchpad *lp = (MutaraLaunchpad *)user_data;
    if (!lp->is_open) {
        return FALSE;
    }
    int slot = hit_test_slot(lp, ev->x, ev->y);
    int cat = hit_test_category(lp, ev->x, ev->y);
    bool clr = lp->query_len > 0 && ev->x >= lp->clear_rc.x &&
               ev->x <= lp->clear_rc.x + lp->clear_rc.width && ev->y >= lp->clear_rc.y &&
               ev->y <= lp->clear_rc.y + lp->clear_rc.height;
    if (slot != lp->hovered_slot || cat != lp->hovered_cat || clr != lp->clear_hovered) {
        lp->hovered_slot = slot;
        lp->hovered_cat = cat;
        lp->clear_hovered = clr;
        gtk_widget_queue_draw(lp->win);
    }
    return TRUE;
}

static gboolean on_lp_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer user_data) {
    (void)w;
    MutaraLaunchpad *lp = (MutaraLaunchpad *)user_data;
    if (!lp->is_open || lp->total_pages <= 1) {
        return FALSE;
    }
    int step = 0;
    if (ev->direction == GDK_SCROLL_DOWN || ev->direction == GDK_SCROLL_RIGHT) {
        step = +1;
    } else if (ev->direction == GDK_SCROLL_UP || ev->direction == GDK_SCROLL_LEFT) {
        step = -1;
    } else if (ev->direction == GDK_SCROLL_SMOOTH) {
        if (ev->delta_y > 0.3 || ev->delta_x > 0.3) {
            step = +1;
        } else if (ev->delta_y < -0.3 || ev->delta_x < -0.3) {
            step = -1;
        }
    }
    if (step != 0) {
        int next_page = lp->current_page + step;
        if (next_page >= 0 && next_page < lp->total_pages) {
            lp->current_page = next_page;
            lp->selected_slot = 0;
            rebuild_filtered_list(lp);
            gtk_widget_queue_draw(lp->win);
        }
    }
    return TRUE;
}

static gboolean on_lp_key_press(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    (void)w;
    MutaraLaunchpad *lp = (MutaraLaunchpad *)user_data;
    if (!lp->is_open) {
        return FALSE;
    }

    int count = current_page_item_count(lp, NULL);
    guint kv = ev->keyval;

    if (kv == GDK_KEY_Super_L || kv == GDK_KEY_Super_R) {
        if ((ev->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SHIFT_MASK)) == 0) {
            lp->super_tap_armed = true;
        } else {
            lp->super_tap_armed = false;
        }
        return TRUE;
    }
    lp->super_tap_armed = false;

    if (kv == GDK_KEY_F1 && (ev->state & GDK_MOD1_MASK) != 0) {
        mutara_launchpad_close(lp);
        return TRUE;
    }

    if (kv == GDK_KEY_Escape) {
        if (lp->query_len > 0) {
            lp->query[0] = '\0';
            lp->query_len = 0;
            lp->current_page = 0;
            lp->selected_slot = 0;
            rebuild_filtered_list(lp);
            gtk_widget_queue_draw(lp->win);
        } else {
            mutara_launchpad_close(lp);
        }
        return TRUE;
    }
    if (kv == GDK_KEY_Return || kv == GDK_KEY_KP_Enter) {
        if (lp->selected_slot >= 0 && lp->selected_slot < count) {
            launch_selected_slot(lp, lp->selected_slot);
        }
        return TRUE;
    }
    if (kv == GDK_KEY_Page_Down) {
        if (lp->current_page + 1 < lp->total_pages) {
            lp->current_page++;
            lp->selected_slot = 0;
            rebuild_filtered_list(lp);
            gtk_widget_queue_draw(lp->win);
        }
        return TRUE;
    }
    if (kv == GDK_KEY_Page_Up) {
        if (lp->current_page > 0) {
            lp->current_page--;
            lp->selected_slot = 0;
            rebuild_filtered_list(lp);
            gtk_widget_queue_draw(lp->win);
        }
        return TRUE;
    }
    if (kv == GDK_KEY_Tab || kv == GDK_KEY_ISO_Left_Tab) {
        int dir = ((ev->state & GDK_SHIFT_MASK) != 0 || kv == GDK_KEY_ISO_Left_Tab) ? -1 : +1;
        int next_cat = ((int)lp->active_cat + dir + MUTARA_LP_CAT_COUNT) % MUTARA_LP_CAT_COUNT;
        lp->active_cat = (MutaraLaunchpadCategory)next_cat;
        lp->current_page = 0;
        lp->selected_slot = 0;
        rebuild_filtered_list(lp);
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }
    if (kv == GDK_KEY_Right && count > 0) {
        if (lp->selected_slot + 1 < count) {
            lp->selected_slot++;
        } else if (lp->current_page + 1 < lp->total_pages) {
            lp->current_page++;
            lp->selected_slot = 0;
            rebuild_filtered_list(lp);
        }
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }
    if (kv == GDK_KEY_Left && count > 0) {
        if (lp->selected_slot > 0) {
            lp->selected_slot--;
        } else if (lp->current_page > 0) {
            lp->current_page--;
            rebuild_filtered_list(lp);
            int prev_cnt = current_page_item_count(lp, NULL);
            lp->selected_slot = prev_cnt > 0 ? (prev_cnt - 1) : 0;
        }
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }
    if (kv == GDK_KEY_Down && count > 0) {
        if (lp->selected_slot + LP_COLS < count) {
            lp->selected_slot += LP_COLS;
            gtk_widget_queue_draw(lp->win);
        }
        return TRUE;
    }
    if (kv == GDK_KEY_Up && count > 0) {
        if (lp->selected_slot - LP_COLS >= 0) {
            lp->selected_slot -= LP_COLS;
            gtk_widget_queue_draw(lp->win);
        }
        return TRUE;
    }
    if (kv == GDK_KEY_BackSpace) {
        if (lp->query_len > 0) {
            while (lp->query_len > 0) {
                unsigned char c = (unsigned char)lp->query[--lp->query_len];
                lp->query[lp->query_len] = '\0';
                if ((c & 0xC0U) != 0x80U) {
                    break;
                }
            }
            lp->current_page = 0;
            lp->selected_slot = 0;
            rebuild_filtered_list(lp);
            gtk_widget_queue_draw(lp->win);
        }
        return TRUE;
    }
    if ((ev->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK)) == GDK_CONTROL_MASK &&
        (kv == GDK_KEY_u || kv == GDK_KEY_U)) {
        lp->query[0] = '\0';
        lp->query_len = 0;
        lp->current_page = 0;
        lp->selected_slot = 0;
        rebuild_filtered_list(lp);
        gtk_widget_queue_draw(lp->win);
        return TRUE;
    }

    if ((ev->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK)) == 0) {
        gunichar uc = gdk_keyval_to_unicode(kv);
        if (g_unichar_isprint(uc)) {
            char utf8[8];
            int ulen = g_unichar_to_utf8(uc, utf8);
            if (ulen > 0 && lp->query_len + (size_t)ulen + 1 < sizeof(lp->query)) {
                memcpy(lp->query + lp->query_len, utf8, (size_t)ulen);
                lp->query_len += (size_t)ulen;
                lp->query[lp->query_len] = '\0';
                lp->current_page = 0;
                lp->selected_slot = 0;
                rebuild_filtered_list(lp);
                gtk_widget_queue_draw(lp->win);
                return TRUE;
            }
        }
    }
    return FALSE;
}

static gboolean on_lp_key_release(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    (void)w;
    MutaraLaunchpad *lp = (MutaraLaunchpad *)user_data;
    if (!lp || !lp->is_open) {
        return FALSE;
    }
    guint kv = ev->keyval;
    if ((kv == GDK_KEY_Super_L || kv == GDK_KEY_Super_R) && lp->super_tap_armed) {
        lp->super_tap_armed = false;
        mutara_launchpad_close(lp);
        return TRUE;
    }
    return FALSE;
}

MutaraLaunchpad *mutara_launchpad_create(void) {
    MutaraLaunchpad *lp = calloc(1, sizeof(*lp));
    if (!lp) {
        return NULL;
    }
    lp->hovered_cat = -1;
    lp->hovered_slot = -1;
    lp->selected_slot = 0;

    GtkWidget *win = gtk_window_new(GTK_WINDOW_POPUP);
    GdkScreen *screen = gtk_widget_get_screen(win);
    GdkVisual *rgba = screen ? gdk_screen_get_rgba_visual(screen) : NULL;
    if (rgba) {
        gtk_widget_set_visual(win, rgba);
    }
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(win), GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(win), TRUE);
    gtk_widget_set_app_paintable(win, TRUE);
    gtk_widget_set_can_focus(win, TRUE);
    gtk_widget_add_events(
        win,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
            GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK
    );

    g_signal_connect(win, "draw", G_CALLBACK(on_lp_draw), lp);
    g_signal_connect(win, "button-press-event", G_CALLBACK(on_lp_button_press), lp);
    g_signal_connect(win, "motion-notify-event", G_CALLBACK(on_lp_motion), lp);
    g_signal_connect(win, "scroll-event", G_CALLBACK(on_lp_scroll), lp);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_lp_key_press), lp);
    g_signal_connect(win, "key-release-event", G_CALLBACK(on_lp_key_release), lp);

    lp->win = win;
    return lp;
}

void mutara_launchpad_destroy(MutaraLaunchpad *lp) {
    if (!lp) {
        return;
    }
    mutara_launchpad_close(lp);
    free_launchpad_apps(lp);
    if (lp->raw_bg) {
        cairo_surface_destroy(lp->raw_bg);
        lp->raw_bg = NULL;
    }
    if (lp->blur_bg) {
        cairo_surface_destroy(lp->blur_bg);
        lp->blur_bg = NULL;
    }
    if (lp->win) {
        gtk_widget_destroy(lp->win);
        lp->win = NULL;
    }
    free(lp);
}

bool mutara_launchpad_is_open(const MutaraLaunchpad *lp) {
    return lp && lp->is_open;
}

void mutara_launchpad_set_style(MutaraLaunchpad *lp, MutaraVisualStyle style) {
    if (!lp) {
        return;
    }
    lp->style = style;
    if (lp->is_open && lp->win) {
        gtk_widget_queue_draw(lp->win);
    }
}

static void show_launchpad_window(MutaraLaunchpad *lp, MutaraVisualStyle style, bool preview_only) {
    lp->style = style;
    lp->preview_mode = preview_only;
    lp->super_tap_armed = false;
    lp->query[0] = '\0';
    lp->query_len = 0;
    lp->active_cat = MUTARA_LP_CAT_ALL;
    lp->current_page = 0;
    lp->selected_slot = 0;
    lp->hovered_slot = -1;
    lp->hovered_cat = -1;
    lp->clear_hovered = false;
    rebuild_filtered_list(lp);

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    compute_launchpad_layout(lp, mon.width, mon.height);

    int win_w = lp->card_w + MUTARA_GLASS_PAD * 2;
    int win_h = lp->card_h + MUTARA_GLASS_PAD * 2;
    int win_x = mon.x + (mon.width - win_w) / 2;
    int win_y = mon.y + (mon.height - win_h) / 2;

    if (lp->style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(),
            win_x,
            win_y,
            win_w,
            win_h,
            &lp->raw_bg,
            &lp->blur_bg
        );
    } else {
        if (lp->raw_bg) {
            cairo_surface_destroy(lp->raw_bg);
            lp->raw_bg = NULL;
        }
        if (lp->blur_bg) {
            cairo_surface_destroy(lp->blur_bg);
            lp->blur_bg = NULL;
        }
    }

    gtk_widget_set_size_request(lp->win, win_w, win_h);
    gtk_window_resize(GTK_WINDOW(lp->win), win_w, win_h);
    gtk_window_move(GTK_WINDOW(lp->win), win_x, win_y);
    gtk_widget_show_all(lp->win);
    mutara_apply_rounded_window_shape(lp->win, lp->card_w, lp->card_h, LP_RADIUS);

    GdkWindow *gw = gtk_widget_get_window(lp->win);
    if (gw) {
        gdk_window_move_resize(gw, win_x, win_y, win_w, win_h);
        gdk_window_raise(gw);
    }
    lp->is_open = true;

    if (!preview_only && gw) {
        GdkDisplay *disp = gtk_widget_get_display(lp->win);
        GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
        if (seat) {
            (void)gdk_seat_grab(
                seat, gw, GDK_SEAT_CAPABILITY_ALL, TRUE, NULL, NULL, NULL, NULL
            );
        }
    }
    gtk_widget_queue_draw(lp->win);
}

static time_t dir_mtime_or_zero(const char *path) {
    struct stat st;
    if (path && stat(path, &st) == 0) {
        return st.st_mtime;
    }
    return 0;
}

void mutara_launchpad_open(MutaraLaunchpad *lp, MutaraVisualStyle style, bool preview_only) {
    if (!lp) {
        return;
    }
    if (lp->is_open) {
        mutara_launchpad_close(lp);
    }
    char usr_apps[512] = {0};
    const char *xdg_data = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    if (xdg_data && xdg_data[0] != '\0') {
        snprintf(usr_apps, sizeof(usr_apps), "%s/applications", xdg_data);
    } else if (home && home[0] != '\0') {
        snprintf(usr_apps, sizeof(usr_apps), "%s/.local/share/applications", home);
    }
    time_t sys_mt = dir_mtime_or_zero("/usr/share/applications");
    time_t usr_mt = dir_mtime_or_zero(usr_apps);
    if (!lp->apps_loaded || lp->apps_sys_mtime != sys_mt || lp->apps_usr_mtime != usr_mt) {
        reload_system_apps(lp);
        lp->apps_loaded = true;
        lp->apps_sys_mtime = sys_mt;
        lp->apps_usr_mtime = usr_mt;
    }
    show_launchpad_window(lp, style, preview_only);
}

void mutara_launchpad_toggle(MutaraLaunchpad *lp, MutaraVisualStyle style) {
    if (!lp) {
        return;
    }
    if (lp->is_open) {
        mutara_launchpad_close(lp);
    } else {
        mutara_launchpad_open(lp, style, false);
    }
}

void mutara_launchpad_close(MutaraLaunchpad *lp) {
    if (!lp || !lp->is_open) {
        return;
    }
    lp->super_tap_armed = false;
    release_lp_grabs(lp);
    lp->is_open = false;
    if (lp->win && gtk_widget_get_visible(lp->win)) {
        gtk_widget_hide(lp->win);
    }
}

void mutara_launchpad_populate_preview_mock(MutaraLaunchpad *lp, MutaraVisualStyle style) {
    if (!lp) {
        return;
    }
    free_launchpad_apps(lp);
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    if (theme) {
        gtk_icon_theme_append_search_path(
            theme, "/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/icons-src"
        );
        gtk_icon_theme_append_search_path(
            theme, "/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/icons-src/places"
        );
    }

    static const struct {
        const char *id;
        const char *name;
        const char *icon;
        MutaraLaunchpadCategory cat;
    } mocks[] = {
        {"org.kde.dolphin.desktop", "Dolphin Files", "folder", MUTARA_LP_CAT_SYSTEM},
        {"kitty.desktop", "Kitty Terminal", "utilities-terminal", MUTARA_LP_CAT_SYSTEM},
        {"mutara-control-center.desktop", "Control Center", "mutara-control-center", MUTARA_LP_CAT_SYSTEM},
        {"mutara-app-center.desktop", "App Center", "mutara-app-center", MUTARA_LP_CAT_SYSTEM},
        {"firefox.desktop", "Firefox Web", "firefox", MUTARA_LP_CAT_INTERNET},
        {"mutara-remote.desktop", "Mutara Remote", "mutara-remote", MUTARA_LP_CAT_INTERNET},
        {"mutara-pterodactyl.desktop", "Pterodactyl", "drive-harddisk", MUTARA_LP_CAT_DEV},
        {"code.desktop", "Code Editor", "folder-code", MUTARA_LP_CAT_DEV},
        {"Waydroid.desktop", "Waydroid Android", "application-vnd.android.package-archive", MUTARA_LP_CAT_SYSTEM},
        {"wine.desktop", "Wine Runtime", "application-x-ms-dos-executable", MUTARA_LP_CAT_UTILITIES},
        {"wireshark.desktop", "Packet Audit", "network-workgroup", MUTARA_LP_CAT_DEV},
        {"archive.desktop", "Archive Manager", "application-zip", MUTARA_LP_CAT_UTILITIES},
        {"viewer.desktop", "Image Viewer", "image-x-generic", MUTARA_LP_CAT_MEDIA},
        {"music.desktop", "Audio Player", "audio-x-generic", MUTARA_LP_CAT_MEDIA},
        {"video.desktop", "Media Player", "video-x-generic", MUTARA_LP_CAT_MEDIA},
        {"notes.desktop", "Markdown Notes", "text-markdown", MUTARA_LP_CAT_UTILITIES},
    };

    int n = (int)(sizeof(mocks) / sizeof(mocks[0]));
    for (int i = 0; i < n; i++) {
        LaunchpadAppItem *dst = &lp->apps[lp->app_count];
        memset(dst, 0, sizeof(*dst));
        snprintf(dst->id, sizeof(dst->id), "%s", mocks[i].id);
        snprintf(dst->name, sizeof(dst->name), "%s", mocks[i].name);
        dst->category = mocks[i].cat;
        char svg_guess[512];
        snprintf(
            svg_guess,
            sizeof(svg_guess),
            "/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/icons-src/%s.svg",
            mocks[i].icon
        );
        if (access(svg_guess, R_OK) != 0) {
            snprintf(
                svg_guess,
                sizeof(svg_guess),
                "/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/icons-src/places/%s.svg",
                mocks[i].icon
            );
        }
        if (access(svg_guess, R_OK) != 0) {
            snprintf(
                svg_guess,
                sizeof(svg_guess),
                "/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/icons-src/mimetypes/%s.svg",
                mocks[i].icon
            );
        }
        if (access(svg_guess, R_OK) != 0) {
            snprintf(
                svg_guess,
                sizeof(svg_guess),
                "/mnt/hdd/home/mukti/Projects/MutaraOS/design-system/icons-src/devices/%s.svg",
                mocks[i].icon
            );
        }
        const char *icon_ref = (access(svg_guess, R_OK) == 0) ? svg_guess : mocks[i].icon;
        dst->icon_surf = load_app_icon_surface(theme, NULL, icon_ref, dst->name, i);
        lp->app_count++;
    }
    show_launchpad_window(lp, style, true);
}

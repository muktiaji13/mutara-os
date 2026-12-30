/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "dock.h"
#include "dock_core.h"
#include "launchpad_core.h"
#include "x11_windows.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <cairo.h>
#include <ctype.h>
#include <dirent.h>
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
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define DOCK_EDGE_POLL_MS 250
#define DOCK_TIP_H 28
#define DOCK_TIP_RADIUS 8.0

typedef struct {
    Window xid;
    cairo_surface_t *surf;
    bool alive;
} DockIconCacheEntry;

typedef struct {
    bool is_pinned;
    bool is_launchpad;
    char desktop_id[128];
    char name[128];
    char exec_cmd[512];
    char startup_wm_class[128];
    bool terminal;
    GAppInfo *app_info;
    cairo_surface_t *icon_surf;

    /* Live X11 running state */
    bool is_running;
    bool is_focused;
    bool is_minimized;
    Window primary_xid;
    uint32_t primary_ws;
} DockItem;

struct MutaraDock {
    GtkWidget *win;
    GtkWidget *tip_win;
    GtkWidget *ctx_menu;

    bool enabled;
    bool preview_mode;
    bool hovered;
    bool edge_revealed;
    bool menu_open;
    bool pinned_loaded;
    bool wm_dirty;
    time_t launchers_mtime;

    MutaraVisualStyle style;
    bool ram_saver;

    DockItem pinned[MUTARA_DOCK_MAX_ITEMS];
    int pinned_count;

    DockItem slots[MUTARA_DOCK_MAX_ITEMS];
    int unpinned_count;
    MutaraDockGeometry geom;

    /* Event-driven X11 window & _NET_WM_ICON cache (0 X11 icon queries on idle ticks) */
    MutaraWindowItem cached_wins[MUTARA_MAX_SWITCHER_WINDOWS];
    int cached_win_count;
    uint32_t cached_cur_ws;
    Window cached_active_xid;
    bool cached_showing_desktop;
    DockIconCacheEntry icon_cache[MUTARA_DOCK_MAX_ITEMS];

    int hovered_slot;
    int menu_slot;
    char tip_text[128];
    int tip_w;

    guint poll_timer_id;
    cairo_surface_t *raw_bg;
    cairo_surface_t *blur_bg;

    MutaraDockLaunchpadToggleFn on_launchpad_toggle;
    MutaraDockIsObscuredFn is_obscured_cb;
    void *user_data;
};

static const char *const k_default_pinned_ids[] = {
    "mutara-launchpad.desktop",
    "org.kde.dolphin.desktop",
    "kitty.desktop",
    "firefox.desktop",
    "org.mutara.AppCenter.desktop",
    "org.mutara.ControlCenter.desktop",
};

static void free_dock_item_resources(DockItem *it) {
    if (it->icon_surf) {
        cairo_surface_destroy(it->icon_surf);
        it->icon_surf = NULL;
    }
    if (it->app_info) {
        g_object_unref(it->app_info);
        it->app_info = NULL;
    }
}

static void clear_pinned_items(MutaraDock *dock) {
    for (int i = 0; i < dock->pinned_count; i++) {
        free_dock_item_resources(&dock->pinned[i]);
    }
    dock->pinned_count = 0;
    memset(dock->pinned, 0, sizeof(dock->pinned));
}

static void clear_unpinned_slots(MutaraDock *dock) {
    for (int i = dock->pinned_count; i < dock->geom.total_count; i++) {
        if (!dock->slots[i].is_pinned && dock->slots[i].icon_surf) {
            cairo_surface_destroy(dock->slots[i].icon_surf);
            dock->slots[i].icon_surf = NULL;
        }
    }
    dock->unpinned_count = 0;
}

static cairo_surface_t *render_dock_fallback_badge(const char *name, int icon_px, int seed) {
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, icon_px, icon_px);
    cairo_t *cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    mutara_add_rounded_rect_path(
        cr, 2.0, 2.0, (double)icon_px - 4.0, (double)icon_px - 4.0, 10.0
    );
    cairo_pattern_t *bg = cairo_pattern_create_linear(0.0, 2.0, 0.0, (double)icon_px - 2.0);
    if ((seed % 2) == 0) {
        cairo_pattern_add_color_stop_rgb(bg, 0.0, 37.0 / 255.0, 99.0 / 255.0, 235.0 / 255.0);
        cairo_pattern_add_color_stop_rgb(bg, 1.0, 24.0 / 255.0, 36.0 / 255.0, 68.0 / 255.0);
    } else {
        cairo_pattern_add_color_stop_rgb(bg, 0.0, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
        cairo_pattern_add_color_stop_rgb(bg, 1.0, 17.0 / 255.0, 36.0 / 255.0, 58.0 / 255.0);
    }
    cairo_set_source(cr, bg);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(bg);

    cairo_set_source_rgba(cr, 241.0 / 255.0, 245.0 / 255.0, 249.0 / 255.0, 0.35);
    cairo_set_line_width(cr, 1.1);
    cairo_stroke(cr);

    char initial[4] = "M";
    if (name && name[0] != '\0') {
        for (const char *p = name; *p; p++) {
            if (isalnum((unsigned char)*p)) {
                initial[0] = (char)toupper((unsigned char)*p);
                initial[1] = '\0';
                break;
            }
        }
    }
    mutara_draw_pango_text(
        cr,
        "Inter Bold 14",
        initial,
        4.0,
        (double)icon_px * 0.5,
        (double)icon_px - 8.0,
        PANGO_ALIGN_CENTER,
        true,
        248.0 / 255.0,
        250.0 / 255.0,
        252.0 / 255.0
    );
    cairo_destroy(cr);
    return surf;
}

static cairo_surface_t *scale_pixbuf_to_surface(GdkPixbuf *pb, int px) {
    if (!pb) {
        return NULL;
    }
    GdkPixbuf *scaled = pb;
    if (gdk_pixbuf_get_width(pb) != px || gdk_pixbuf_get_height(pb) != px) {
        scaled = gdk_pixbuf_scale_simple(pb, px, px, GDK_INTERP_BILINEAR);
    }
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, px, px);
    cairo_t *cr = cairo_create(surf);
    gdk_cairo_set_source_pixbuf(cr, scaled ? scaled : pb, 0.0, 0.0);
    cairo_paint(cr);
    cairo_destroy(cr);
    if (scaled && scaled != pb) {
        g_object_unref(scaled);
    }
    return surf;
}

static cairo_surface_t *load_desktop_icon_surface(
    GDesktopAppInfo *dinfo,
    const char *fallback_icon_name,
    const char *app_name,
    int seed
) {
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    GtkIconInfo *info = NULL;
    if (theme && dinfo) {
        GIcon *gicon = g_app_info_get_icon(G_APP_INFO(dinfo));
        if (gicon) {
            info = gtk_icon_theme_lookup_by_gicon(
                theme, gicon, MUTARA_DOCK_ICON_PX, GTK_ICON_LOOKUP_FORCE_SIZE
            );
        }
    }
    if (!info && theme && fallback_icon_name && fallback_icon_name[0] != '\0') {
        info = gtk_icon_theme_lookup_icon(
            theme, fallback_icon_name, MUTARA_DOCK_ICON_PX, GTK_ICON_LOOKUP_FORCE_SIZE
        );
    }
    if (info) {
        GdkPixbuf *pb = gtk_icon_info_load_icon(info, NULL);
        g_object_unref(info);
        if (pb) {
            cairo_surface_t *s = scale_pixbuf_to_surface(pb, MUTARA_DOCK_ICON_PX);
            g_object_unref(pb);
            if (s) {
                return s;
            }
        }
    }
    return render_dock_fallback_badge(app_name, MUTARA_DOCK_ICON_PX, seed);
}

static cairo_surface_t *scale_existing_surface(cairo_surface_t *src, int dst_px) {
    if (!src) {
        return NULL;
    }
    int sw = cairo_image_surface_get_width(src);
    int sh = cairo_image_surface_get_height(src);
    if (sw <= 0 || sh <= 0) {
        return NULL;
    }
    cairo_surface_t *dst = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, dst_px, dst_px);
    cairo_t *cr = cairo_create(dst);
    cairo_scale(cr, (double)dst_px / (double)sw, (double)dst_px / (double)sh);
    cairo_set_source_surface(cr, src, 0.0, 0.0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_destroy(cr);
    return dst;
}

static bool populate_pinned_from_desktop(
    MutaraDock *dock,
    const char *desktop_path,
    const char *desktop_id
) {
    if (dock->pinned_count >= MUTARA_DOCK_MAX_ITEMS) {
        return false;
    }
    for (int i = 0; i < dock->pinned_count; i++) {
        if (strcasecmp(dock->pinned[i].desktop_id, desktop_id) == 0) {
            return false;
        }
    }

    GDesktopAppInfo *dinfo = NULL;
    if (desktop_path && desktop_path[0] != '\0' && access(desktop_path, R_OK) == 0) {
        dinfo = g_desktop_app_info_new_from_filename(desktop_path);
    }
    if (!dinfo && desktop_id && desktop_id[0] != '\0') {
        dinfo = g_desktop_app_info_new(desktop_id);
    }

    bool is_lp = (desktop_id && strcasecmp(desktop_id, "mutara-launchpad.desktop") == 0);
    if (!dinfo && !is_lp) {
        return false;
    }

    DockItem *dst = &dock->pinned[dock->pinned_count];
    memset(dst, 0, sizeof(*dst));
    dst->is_pinned = true;
    dst->is_launchpad = is_lp;
    snprintf(dst->desktop_id, sizeof(dst->desktop_id), "%s", desktop_id ? desktop_id : "");

    if (dinfo) {
        const char *disp = g_app_info_get_display_name(G_APP_INFO(dinfo));
        if (!disp || disp[0] == '\0') {
            disp = g_app_info_get_name(G_APP_INFO(dinfo));
        }
        snprintf(
            dst->name, sizeof(dst->name), "%s", (disp && disp[0]) ? disp : (is_lp ? "Launchpad" : desktop_id)
        );
        const char *raw_cmd = g_app_info_get_commandline(G_APP_INFO(dinfo));
        if (raw_cmd) {
            (void)mutara_launchpad_strip_exec_codes(raw_cmd, dst->exec_cmd, sizeof(dst->exec_cmd));
        }
        const char *swm = g_desktop_app_info_get_startup_wm_class(dinfo);
        if (swm) {
            snprintf(dst->startup_wm_class, sizeof(dst->startup_wm_class), "%s", swm);
        }
        dst->terminal = g_desktop_app_info_get_boolean(dinfo, "Terminal");
        dst->icon_surf = load_desktop_icon_surface(
            dinfo, is_lp ? "mutara-launchpad" : NULL, dst->name, dock->pinned_count
        );
        dst->app_info = G_APP_INFO(dinfo);
    } else {
        snprintf(dst->name, sizeof(dst->name), "Launchpad");
        snprintf(dst->exec_cmd, sizeof(dst->exec_cmd), "mutara-osd --launchpad");
        dst->icon_surf = load_desktop_icon_surface(
            NULL, "mutara-launchpad", dst->name, dock->pinned_count
        );
    }

    dock->pinned_count++;
    return true;
}

static void resolve_plank_launchers_dir(char *out, size_t cap) {
    const char *override_root = getenv("MUTARA_PLANK_CONFIG_DIR");
    if (override_root && override_root[0] != '\0') {
        snprintf(out, cap, "%s/dock1/launchers", override_root);
        return;
    }
    const char *home = g_get_home_dir();
    snprintf(out, cap, "%s/.config/plank/dock1/launchers", home ? home : "");
}

static void ensure_pinned_items_loaded(MutaraDock *dock) {
    if (dock->preview_mode) {
        return;
    }
    char ldir[512];
    resolve_plank_launchers_dir(ldir, sizeof(ldir));
    struct stat st;
    time_t cur_mtime = (stat(ldir, &st) == 0) ? st.st_mtime : 0;
    if (dock->pinned_loaded && cur_mtime == dock->launchers_mtime && dock->pinned_count > 0) {
        return;
    }
    dock->launchers_mtime = cur_mtime;
    dock->pinned_loaded = true;
    clear_pinned_items(dock);

    /* 1. Try canonical Mutara default order inside plank launchers dir first */
    size_t n_def = sizeof(k_default_pinned_ids) / sizeof(k_default_pinned_ids[0]);
    for (size_t i = 0; i < n_def; i++) {
        char stem[128];
        snprintf(stem, sizeof(stem), "%s", k_default_pinned_ids[i]);
        size_t slen = strlen(stem);
        if (slen > 8) {
            stem[slen - 8] = '\0';
        }
        char di_path[640];
        snprintf(di_path, sizeof(di_path), "%s/%s.dockitem", ldir, stem);
        gchar *contents = NULL;
        if (g_file_get_contents(di_path, &contents, NULL, NULL) && contents) {
            char dpath[512], did[128];
            if (mutara_dock_parse_dockitem(contents, dpath, sizeof(dpath), did, sizeof(did))) {
                (void)populate_pinned_from_desktop(dock, dpath, did);
            }
            g_free(contents);
        }
    }

    /* 2. Load any additional user-pinned .dockitem files */
    DIR *dp = opendir(ldir);
    if (dp) {
        struct dirent *ent = NULL;
        while ((ent = readdir(dp)) != NULL && dock->pinned_count < MUTARA_DOCK_MAX_ITEMS) {
            size_t nlen = strlen(ent->d_name);
            if (nlen <= 9 || strcmp(ent->d_name + nlen - 9, ".dockitem") != 0) {
                continue;
            }
            char di_path[640];
            int wn = snprintf(di_path, sizeof(di_path), "%s/%s", ldir, ent->d_name);
            if (wn <= 0 || (size_t)wn >= sizeof(di_path)) {
                continue;
            }
            gchar *contents = NULL;
            if (g_file_get_contents(di_path, &contents, NULL, NULL) && contents) {
                char dpath[512], did[128];
                if (mutara_dock_parse_dockitem(contents, dpath, sizeof(dpath), did, sizeof(did))) {
                    (void)populate_pinned_from_desktop(dock, dpath, did);
                }
                g_free(contents);
            }
        }
        closedir(dp);
    }

    /* 3. Fallback when plank launchers haven't been seeded yet */
    if (dock->pinned_count == 0) {
        for (size_t i = 0; i < n_def; i++) {
            char sys_path[256];
            snprintf(sys_path, sizeof(sys_path), "/usr/share/applications/%s", k_default_pinned_ids[i]);
            (void)populate_pinned_from_desktop(dock, sys_path, k_default_pinned_ids[i]);
        }
    }
}

static Window query_active_xid(Display *dpy) {
    if (!dpy) {
        return None;
    }
    Atom a_act = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *raw = NULL;
    Window act = None;
    if (XGetWindowProperty(
            dpy,
            DefaultRootWindow(dpy),
            a_act,
            0,
            1,
            False,
            XA_WINDOW,
            &actual_type,
            &actual_fmt,
            &nitems,
            &bytes_after,
            &raw
        ) == Success &&
        raw && actual_fmt == 32 && nitems >= 1) {
        act = *(const Window *)raw;
    }
    if (raw) {
        XFree(raw);
    }
    return act;
}

static bool query_showing_desktop(Display *dpy) {
    if (!dpy) {
        return false;
    }
    Atom a_show = XInternAtom(dpy, "_NET_SHOWING_DESKTOP", False);
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *raw = NULL;
    bool showing = false;
    if (XGetWindowProperty(
            dpy,
            DefaultRootWindow(dpy),
            a_show,
            0,
            1,
            False,
            XA_CARDINAL,
            &actual_type,
            &actual_fmt,
            &nitems,
            &bytes_after,
            &raw
        ) == Success &&
        raw && actual_fmt == 32 && nitems >= 1) {
        showing = (*(const unsigned long *)raw) != 0;
    }
    if (raw) {
        XFree(raw);
    }
    return showing;
}

static bool is_x11_composited(const MutaraDock *dock) {
    if (!dock || !dock->win) {
        return false;
    }
    GdkScreen *screen = gtk_widget_get_screen(dock->win);
    if (!screen || !gdk_screen_get_rgba_visual(screen)) {
        return false;
    }
    GdkDisplay *gdisp = gtk_widget_get_display(dock->win);
    Display *xdpy = gdisp ? GDK_DISPLAY_XDISPLAY(gdisp) : NULL;
    if (!xdpy) {
        return false;
    }
    Atom cm_atom = XInternAtom(xdpy, "_NET_WM_CM_S0", False);
    return XGetSelectionOwner(xdpy, cm_atom) != None;
}

static void apply_dock_window_shape(GtkWidget *win, int w, int h, double radius, bool composited) {
    GdkWindow *gwin = win ? gtk_widget_get_window(win) : NULL;
    if (!gwin) {
        return;
    }
    if (composited) {
        gdk_window_shape_combine_region(gwin, NULL, 0, 0);
        return;
    }
    cairo_surface_t *mask = cairo_image_surface_create(CAIRO_FORMAT_A1, w, h);
    if (cairo_surface_status(mask) == CAIRO_STATUS_SUCCESS) {
        cairo_t *cr = cairo_create(mask);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
        mutara_add_rounded_rect_path(cr, 0.0, 0.0, (double)w, (double)h, radius);
        cairo_fill(cr);
        cairo_destroy(cr);
        cairo_region_t *reg = gdk_cairo_region_create_from_surface(mask);
        if (reg) {
            gdk_window_shape_combine_region(gwin, reg, 0, 0);
            cairo_region_destroy(reg);
        }
    }
    cairo_surface_destroy(mask);
}

static void hide_tooltip(MutaraDock *dock) {
    if (dock->tip_win && gtk_widget_get_visible(dock->tip_win)) {
        gtk_widget_hide(dock->tip_win);
    }
}

static void show_tooltip_for_slot(MutaraDock *dock, int slot) {
    if (!dock || !dock->tip_win || slot < 0 || slot >= dock->geom.total_count) {
        hide_tooltip(dock);
        return;
    }
    const char *label = dock->slots[slot].name;
    if (!label || label[0] == '\0') {
        hide_tooltip(dock);
        return;
    }
    snprintf(dock->tip_text, sizeof(dock->tip_text), "%s", label);
    int approx_w = (int)strlen(dock->tip_text) * 7 + 26;
    if (approx_w < 68) {
        approx_w = 68;
    }
    if (approx_w > 260) {
        approx_w = 260;
    }
    dock->tip_w = approx_w;

    int slot_cx = dock->geom.pill_x + dock->geom.slot_x[slot] + dock->geom.slot_w / 2;
    int tx = slot_cx - approx_w / 2;
    int ty = dock->geom.pill_y - DOCK_TIP_H - 8;

    gtk_widget_set_size_request(dock->tip_win, approx_w, DOCK_TIP_H);
    gtk_window_resize(GTK_WINDOW(dock->tip_win), approx_w, DOCK_TIP_H);
    gtk_window_move(GTK_WINDOW(dock->tip_win), tx, ty);
    gtk_widget_show_all(dock->tip_win);
    apply_dock_window_shape(
        dock->tip_win, approx_w, DOCK_TIP_H, DOCK_TIP_RADIUS, is_x11_composited(dock)
    );
    if (gtk_widget_get_window(dock->tip_win)) {
        gdk_window_move_resize(gtk_widget_get_window(dock->tip_win), tx, ty, approx_w, DOCK_TIP_H);
        gdk_window_raise(gtk_widget_get_window(dock->tip_win));
    }
    gtk_widget_queue_draw(dock->tip_win);
}

static void clear_icon_cache(MutaraDock *dock) {
    for (int i = 0; i < MUTARA_DOCK_MAX_ITEMS; i++) {
        if (dock->icon_cache[i].surf) {
            cairo_surface_destroy(dock->icon_cache[i].surf);
            dock->icon_cache[i].surf = NULL;
        }
        dock->icon_cache[i].xid = None;
        dock->icon_cache[i].alive = false;
    }
}

static cairo_surface_t *lookup_or_load_cached_unpinned_icon(
    MutaraDock *dock,
    Display *dpy,
    Window xid,
    const char *wm_class,
    const char *fallback_name,
    int seed
) {
    int free_idx = -1;
    for (int i = 0; i < MUTARA_DOCK_MAX_ITEMS; i++) {
        if (dock->icon_cache[i].xid == xid && dock->icon_cache[i].surf) {
            dock->icon_cache[i].alive = true;
            return cairo_surface_reference(dock->icon_cache[i].surf);
        }
        if (dock->icon_cache[i].xid == None && free_idx < 0) {
            free_idx = i;
        }
    }

    cairo_surface_t *loaded =
        mutara_x11_load_single_window_icon(dpy, xid, wm_class, MUTARA_DOCK_ICON_PX);
    cairo_surface_t *scaled = NULL;
    if (loaded) {
        if (cairo_image_surface_get_width(loaded) == MUTARA_DOCK_ICON_PX &&
            cairo_image_surface_get_height(loaded) == MUTARA_DOCK_ICON_PX) {
            scaled = loaded;
        } else {
            scaled = scale_existing_surface(loaded, MUTARA_DOCK_ICON_PX);
            cairo_surface_destroy(loaded);
        }
    }
    if (!scaled) {
        scaled = render_dock_fallback_badge(fallback_name, MUTARA_DOCK_ICON_PX, seed);
    }

    if (free_idx >= 0 && scaled) {
        dock->icon_cache[free_idx].xid = xid;
        dock->icon_cache[free_idx].surf = cairo_surface_reference(scaled);
        dock->icon_cache[free_idx].alive = true;
    }
    return scaled;
}

static void prune_dead_cached_icons(MutaraDock *dock) {
    for (int i = 0; i < MUTARA_DOCK_MAX_ITEMS; i++) {
        if (dock->icon_cache[i].xid != None && !dock->icon_cache[i].alive) {
            if (dock->icon_cache[i].surf) {
                cairo_surface_destroy(dock->icon_cache[i].surf);
                dock->icon_cache[i].surf = NULL;
            }
            dock->icon_cache[i].xid = None;
        }
    }
}

static void on_dock_realize(GtkWidget *win, gpointer user_data);

static void refresh_dock_model_and_visibility(MutaraDock *dock, Display *dpy_in) {
    if (!dock || dock->preview_mode) {
        return;
    }
    bool obscured = dock->is_obscured_cb ? dock->is_obscured_cb(dock->user_data) : false;
    if (!dock->enabled || obscured) {
        hide_tooltip(dock);
        if (dock->win && gtk_widget_get_visible(dock->win)) {
            gtk_widget_hide(dock->win);
        }
        return;
    }

    GdkDisplay *gdisp = gdk_display_get_default();
    Display *dpy = dpy_in ? dpy_in : (gdisp ? GDK_DISPLAY_XDISPLAY(gdisp) : NULL);
    if (!dpy) {
        return;
    }

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    MutaraDockGeometry prev_geom = dock->geom;

    if (dock->wm_dirty || !dock->pinned_loaded) {
        dock->wm_dirty = false;
        ensure_pinned_items_loaded(dock);
        clear_unpinned_slots(dock);

        for (int i = 0; i < MUTARA_DOCK_MAX_ITEMS; i++) {
            dock->icon_cache[i].alive = false;
        }

        for (int i = 0; i < dock->pinned_count; i++) {
            dock->slots[i] = dock->pinned[i];
            dock->slots[i].is_running = false;
            dock->slots[i].is_focused = false;
            dock->slots[i].is_minimized = false;
            dock->slots[i].primary_xid = None;
            dock->slots[i].primary_ws = 0;
        }

        MutaraWorkspaceInfo ws_info;
        memset(&ws_info, 0, sizeof(ws_info));
        (void)mutara_x11_query_workspaces(dpy, &ws_info);
        dock->cached_cur_ws = (uint32_t)(ws_info.current >= 0 ? ws_info.current : 0);
        dock->cached_active_xid = query_active_xid(dpy);
        dock->cached_showing_desktop = query_showing_desktop(dpy);

        dock->cached_win_count = mutara_x11_query_windows(
            dpy, -1, dock->cached_wins, MUTARA_MAX_SWITCHER_WINDOWS, false
        );

        int unpinned = 0;
        for (int w = 0; w < dock->cached_win_count; w++) {
            const MutaraWindowItem *wi = &dock->cached_wins[w];
            bool is_act =
                (dock->cached_active_xid != None && wi->xid == dock->cached_active_xid &&
                 !wi->is_minimized);
            int matched_pin = -1;
            for (int p = 0; p < dock->pinned_count; p++) {
                if (dock->slots[p].is_launchpad) {
                    continue;
                }
                if (mutara_dock_matches_wm_class(
                        dock->slots[p].desktop_id,
                        dock->slots[p].exec_cmd,
                        dock->slots[p].startup_wm_class,
                        wi->wm_class
                    )) {
                    matched_pin = p;
                    break;
                }
            }

            if (matched_pin >= 0) {
                DockItem *pi = &dock->slots[matched_pin];
                bool on_cur =
                    (wi->desktop == dock->cached_cur_ws || wi->desktop == 0xFFFFFFFFU);
                bool prev_on_cur =
                    (pi->primary_ws == dock->cached_cur_ws || pi->primary_ws == 0xFFFFFFFFU);
                if (!pi->is_running || is_act || (on_cur && !prev_on_cur)) {
                    pi->primary_xid = wi->xid;
                    pi->primary_ws = wi->desktop;
                    pi->is_minimized = wi->is_minimized;
                }
                pi->is_running = true;
                if (is_act) {
                    pi->is_focused = true;
                }
            } else if (dock->pinned_count + unpinned < MUTARA_DOCK_MAX_ITEMS) {
                int existing_unpin = -1;
                for (int u = 0; u < unpinned; u++) {
                    const DockItem *ui = &dock->slots[dock->pinned_count + u];
                    if (wi->wm_class[0] != '\0' &&
                        strcasecmp(ui->startup_wm_class, wi->wm_class) == 0) {
                        existing_unpin = dock->pinned_count + u;
                        break;
                    }
                }
                if (existing_unpin >= 0) {
                    DockItem *ui = &dock->slots[existing_unpin];
                    if (ui->primary_xid != None) {
                        for (int ci = 0; ci < MUTARA_DOCK_MAX_ITEMS; ci++) {
                            if (dock->icon_cache[ci].xid == ui->primary_xid) {
                                dock->icon_cache[ci].alive = true;
                            }
                        }
                    }
                    if (is_act) {
                        ui->is_focused = true;
                        ui->primary_xid = wi->xid;
                        ui->primary_ws = wi->desktop;
                        ui->is_minimized = wi->is_minimized;
                    }
                } else {
                    DockItem *ui = &dock->slots[dock->pinned_count + unpinned];
                    memset(ui, 0, sizeof(*ui));
                    ui->is_pinned = false;
                    snprintf(
                        ui->name,
                        sizeof(ui->name),
                        "%s",
                        wi->wm_class[0] ? wi->wm_class : wi->title
                    );
                    snprintf(
                        ui->startup_wm_class, sizeof(ui->startup_wm_class), "%s", wi->wm_class
                    );
                    ui->is_running = true;
                    ui->is_focused = is_act;
                    ui->is_minimized = wi->is_minimized;
                    ui->primary_xid = wi->xid;
                    ui->primary_ws = wi->desktop;
                    ui->icon_surf = lookup_or_load_cached_unpinned_icon(
                        dock, dpy, wi->xid, wi->wm_class, ui->name, dock->pinned_count + unpinned
                    );
                    unpinned++;
                }
            }
        }

        prune_dead_cached_icons(dock);
        dock->unpinned_count = unpinned;
        mutara_dock_compute_geometry(
            mon.x,
            mon.y,
            mon.width,
            mon.height,
            dock->pinned_count,
            dock->unpinned_count,
            &dock->geom
        );
    }

    /* Intelligent auto-hide evaluation against cached active-workspace windows (0 X11 round-trips on edge ticks) */
    int ptr_x = -1, ptr_y = -1;
    if (gdisp) {
        GdkSeat *seat = gdk_display_get_default_seat(gdisp);
        GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
        if (ptr) {
            gdk_device_get_position(ptr, NULL, &ptr_x, &ptr_y);
        }
    }

    if (dock->hovered || dock->menu_open) {
        dock->edge_revealed = true;
    } else if (ptr_x >= 0 &&
               mutara_dock_pointer_in_reveal_edge(
                   mon.x, mon.y, mon.width, mon.height, &dock->geom, ptr_x, ptr_y
               )) {
        dock->edge_revealed = true;
    } else if (ptr_y >= 0 &&
               (ptr_y < dock->geom.pill_y - 16 || ptr_x < dock->geom.pill_x - 36 ||
                ptr_x > dock->geom.pill_x + dock->geom.pill_w + 36)) {
        dock->edge_revealed = false;
    }

    bool should_hide = false;
    if (!dock->cached_showing_desktop && !dock->hovered && !dock->edge_revealed &&
        !dock->menu_open && dock->cached_active_xid != None) {
        for (int w = 0; w < dock->cached_win_count; w++) {
            const MutaraWindowItem *wi = &dock->cached_wins[w];
            bool on_cur = (wi->desktop == dock->cached_cur_ws || wi->desktop == 0xFFFFFFFFU);
            if (wi->xid == dock->cached_active_xid && on_cur &&
                mutara_dock_should_autohide(
                    &dock->geom, wi->x, wi->y, wi->w, wi->h, wi->is_minimized, false
                )) {
                should_hide = true;
                break;
            }
        }
    }

    if (should_hide) {
        dock->hovered_slot = -1;
        hide_tooltip(dock);
        if (gtk_widget_get_visible(dock->win)) {
            gtk_widget_hide(dock->win);
        }
        return;
    }

    bool was_visible = gtk_widget_get_visible(dock->win);
    bool geom_changed =
        (prev_geom.pill_x != dock->geom.pill_x || prev_geom.pill_y != dock->geom.pill_y ||
         prev_geom.pill_w != dock->geom.pill_w || prev_geom.pill_h != dock->geom.pill_h);
    bool composited = is_x11_composited(dock);

    if (!was_visible || geom_changed) {
        if (!composited && dock->style == MUTARA_STYLE_GLASS) {
            if (was_visible) {
                gtk_widget_hide(dock->win);
            }
            mutara_capture_frosted_backdrop(
                gdisp,
                dock->geom.pill_x,
                dock->geom.pill_y,
                dock->geom.pill_w,
                dock->geom.pill_h,
                &dock->raw_bg,
                &dock->blur_bg
            );
        }
        gtk_widget_set_size_request(dock->win, dock->geom.pill_w, dock->geom.pill_h);
        gtk_window_resize(GTK_WINDOW(dock->win), dock->geom.pill_w, dock->geom.pill_h);
        gtk_window_move(GTK_WINDOW(dock->win), dock->geom.pill_x, dock->geom.pill_y);
        if (!was_visible) {
            gtk_widget_show_all(dock->win);
        }
        on_dock_realize(dock->win, dock);
        apply_dock_window_shape(
            dock->win, dock->geom.pill_w, dock->geom.pill_h, MUTARA_DOCK_RADIUS, composited
        );
        if (gtk_widget_get_window(dock->win)) {
            gdk_window_move_resize(
                gtk_widget_get_window(dock->win),
                dock->geom.pill_x,
                dock->geom.pill_y,
                dock->geom.pill_w,
                dock->geom.pill_h
            );
            gdk_window_raise(gtk_widget_get_window(dock->win));
        }
    }
    gtk_widget_queue_draw(dock->win);
}

static gboolean on_dock_poll_timer(gpointer user_data) {
    MutaraDock *dock = (MutaraDock *)user_data;
    if (!dock || !dock->enabled || dock->preview_mode) {
        dock->poll_timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    refresh_dock_model_and_visibility(dock, NULL);
    return G_SOURCE_CONTINUE;
}

static void launch_dock_item_new_instance(MutaraDock *dock, const DockItem *item) {
    if (!item) {
        return;
    }
    if (item->is_launchpad) {
        if (dock && dock->on_launchpad_toggle) {
            dock->on_launchpad_toggle(dock->user_data);
        }
        return;
    }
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

static void send_close_window_ewmh(Display *dpy, Window xid) {
    if (!dpy || xid == None) {
        return;
    }
    Window root = DefaultRootWindow(dpy);
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.send_event = True;
    ev.xclient.window = xid;
    ev.xclient.message_type = XInternAtom(dpy, "_NET_CLOSE_WINDOW", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = CurrentTime;
    ev.xclient.data.l[1] = 2L;
    XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XSync(dpy, False);
}

static void on_ctx_open_activate(GtkMenuItem *mi, gpointer user_data) {
    (void)mi;
    MutaraDock *dock = (MutaraDock *)user_data;
    if (dock->menu_slot >= 0 && dock->menu_slot < dock->geom.total_count) {
        const DockItem *it = &dock->slots[dock->menu_slot];
        if (it->is_pinned) {
            launch_dock_item_new_instance(dock, it);
        } else if (it->primary_xid != None) {
            Display *dpy = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
            if (dpy) {
                mutara_x11_activate_window(dpy, it->primary_xid);
            }
        }
    }
}

static void on_ctx_close_activate(GtkMenuItem *mi, gpointer user_data) {
    (void)mi;
    MutaraDock *dock = (MutaraDock *)user_data;
    if (dock->menu_slot >= 0 && dock->menu_slot < dock->geom.total_count) {
        const DockItem *it = &dock->slots[dock->menu_slot];
        if (it->primary_xid != None) {
            Display *dpy = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
            send_close_window_ewmh(dpy, it->primary_xid);
        }
    }
}

static void on_ctx_menu_deactivate(GtkMenuShell *ms, gpointer user_data) {
    (void)ms;
    MutaraDock *dock = (MutaraDock *)user_data;
    dock->menu_open = false;
}

static void popup_slot_context_menu(MutaraDock *dock, int slot, GdkEventButton *ev) {
    if (slot < 0 || slot >= dock->geom.total_count) {
        return;
    }
    const DockItem *it = &dock->slots[slot];
    if (dock->ctx_menu) {
        gtk_widget_destroy(dock->ctx_menu);
        dock->ctx_menu = NULL;
    }
    dock->menu_slot = slot;
    dock->menu_open = true;
    hide_tooltip(dock);

    GtkWidget *menu = gtk_menu_new();
    g_signal_connect(menu, "deactivate", G_CALLBACK(on_ctx_menu_deactivate), dock);

    GtkWidget *hdr = gtk_menu_item_new_with_label(it->name[0] ? it->name : "Application");
    gtk_widget_set_sensitive(hdr, FALSE);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), hdr);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    GtkWidget *open_mi = gtk_menu_item_new_with_label(
        it->is_launchpad ? "Toggle Launchpad" : (it->is_pinned ? "Open / New Window" : "Focus Window")
    );
    g_signal_connect(open_mi, "activate", G_CALLBACK(on_ctx_open_activate), dock);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), open_mi);

    if (it->is_running && it->primary_xid != None) {
        GtkWidget *close_mi = gtk_menu_item_new_with_label("Close Window");
        g_signal_connect(close_mi, "activate", G_CALLBACK(on_ctx_close_activate), dock);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), close_mi);
    }

    gtk_widget_show_all(menu);
    dock->ctx_menu = menu;
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
}

static void paint_dock_background(GtkWidget *widget, cairo_t *cr, const MutaraDock *dock) {
    bool composited = is_x11_composited(dock);
    double w = (double)dock->geom.pill_w;
    double h = (double)dock->geom.pill_h;

    cairo_save(cr);
    if (composited) {
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    } else if (dock->raw_bg && dock->style == MUTARA_STYLE_GLASS) {
        cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
        cairo_set_source_surface(cr, dock->raw_bg, 0.0, 0.0);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    } else {
        cairo_set_source_rgb(cr, 17.0 / 255.0, 24.0 / 255.0, 39.0 / 255.0);
        cairo_paint(cr);
    }
    cairo_restore(cr);

    (void)widget;
    if (dock->style == MUTARA_STYLE_SOLID) {
        mutara_add_rounded_rect_path(cr, 0.5, 0.5, w - 1.0, h - 1.0, MUTARA_DOCK_RADIUS);
        cairo_set_source_rgba(cr, 17.0 / 255.0, 24.0 / 255.0, 39.0 / 255.0, composited ? 0.95 : 1.0);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgb(cr, 51.0 / 255.0, 65.0 / 255.0, 85.0 / 255.0);
        cairo_stroke(cr);
        return;
    }

    /* Frosted Glass Dock Pill */
    cairo_save(cr);
    mutara_add_rounded_rect_path(cr, 0.6, 0.6, w - 1.2, h - 1.2, MUTARA_DOCK_RADIUS);
    cairo_clip(cr);

    if (!composited && dock->blur_bg) {
        cairo_set_source_surface(cr, dock->blur_bg, 0.0, 0.0);
        cairo_paint(cr);
    }

    cairo_pattern_t *tint = cairo_pattern_create_linear(0.0, 0.0, 0.0, h);
    cairo_pattern_add_color_stop_rgba(tint, 0.0, 68.0 / 255.0, 96.0 / 255.0, 140.0 / 255.0, 0.42);
    cairo_pattern_add_color_stop_rgba(tint, 0.48, 28.0 / 255.0, 42.0 / 255.0, 68.0 / 255.0, 0.34);
    cairo_pattern_add_color_stop_rgba(tint, 1.0, 15.0 / 255.0, 23.0 / 255.0, 42.0 / 255.0, 0.46);
    cairo_set_source(cr, tint);
    cairo_paint(cr);
    cairo_pattern_destroy(tint);

    cairo_pattern_t *sheen = cairo_pattern_create_linear(0.0, 0.0, w * 0.72, h);
    cairo_pattern_add_color_stop_rgba(sheen, 0.0, 1.0, 1.0, 1.0, 0.19);
    cairo_pattern_add_color_stop_rgba(sheen, 0.38, 1.0, 1.0, 1.0, 0.06);
    cairo_pattern_add_color_stop_rgba(sheen, 0.62, 1.0, 1.0, 1.0, 0.0);
    cairo_pattern_add_color_stop_rgba(sheen, 1.0, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.08);
    cairo_set_source(cr, sheen);
    cairo_paint(cr);
    cairo_pattern_destroy(sheen);

    cairo_pattern_t *grain = mutara_get_frost_grain_pattern();
    if (grain) {
        cairo_set_source(cr, grain);
        cairo_paint(cr);
    }
    cairo_restore(cr);

    cairo_pattern_t *rim = cairo_pattern_create_linear(0.0, 0.0, w, h);
    cairo_pattern_add_color_stop_rgba(rim, 0.0, 1.0, 1.0, 1.0, 0.48);
    cairo_pattern_add_color_stop_rgba(rim, 0.48, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.32);
    cairo_pattern_add_color_stop_rgba(rim, 1.0, 226.0 / 255.0, 232.0 / 255.0, 240.0 / 255.0, 0.24);
    mutara_add_rounded_rect_path(cr, 0.6, 0.6, w - 1.2, h - 1.2, MUTARA_DOCK_RADIUS);
    cairo_set_line_width(cr, 1.2);
    cairo_set_source(cr, rim);
    cairo_stroke(cr);
    cairo_pattern_destroy(rim);

    cairo_pattern_t *inner = cairo_pattern_create_linear(0.0, 1.0, 0.0, h * 0.52);
    cairo_pattern_add_color_stop_rgba(inner, 0.0, 1.0, 1.0, 1.0, 0.18);
    cairo_pattern_add_color_stop_rgba(inner, 1.0, 1.0, 1.0, 1.0, 0.0);
    mutara_add_rounded_rect_path(
        cr, 1.6, 1.6, w - 3.2, h - 3.2, MUTARA_DOCK_RADIUS - 1.0
    );
    cairo_set_line_width(cr, 1.0);
    cairo_set_source(cr, inner);
    cairo_stroke(cr);
    cairo_pattern_destroy(inner);
}

static gboolean on_dock_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraDock *dock = (MutaraDock *)user_data;
    paint_dock_background(widget, cr, dock);

    if (dock->geom.divider_x > 0) {
        double dx = (double)dock->geom.divider_x + 0.5;
        cairo_set_source_rgba(cr, 226.0 / 255.0, 232.0 / 255.0, 240.0 / 255.0, 0.26);
        cairo_set_line_width(cr, 1.0);
        cairo_move_to(cr, dx, 13.0);
        cairo_line_to(cr, dx, (double)dock->geom.pill_h - 13.0);
        cairo_stroke(cr);
    }

    for (int i = 0; i < dock->geom.total_count; i++) {
        const DockItem *it = &dock->slots[i];
        double sx = (double)dock->geom.slot_x[i];
        double sw = (double)dock->geom.slot_w;
        bool hov = (i == dock->hovered_slot);
        double lift = (hov && !dock->ram_saver) ? -3.0 : 0.0;

        if (hov) {
            mutara_add_rounded_rect_path(
                cr, sx + 3.0, 5.0, sw - 6.0, (double)dock->geom.pill_h - 10.0, 10.0
            );
            cairo_set_source_rgba(cr, 241.0 / 255.0, 245.0 / 255.0, 249.0 / 255.0, 0.14);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 226.0 / 255.0, 232.0 / 255.0, 240.0 / 255.0, 0.26);
            cairo_set_line_width(cr, 1.0);
            cairo_stroke(cr);
        }

        if (it->icon_surf) {
            int iw = cairo_image_surface_get_width(it->icon_surf);
            int ih = cairo_image_surface_get_height(it->icon_surf);
            double ix = sx + (sw - (double)dock->geom.icon_px) * 0.5;
            double iy = 7.0 + lift;
            cairo_save(cr);
            cairo_translate(cr, floor(ix), floor(iy));
            if (iw > 0 && ih > 0 && (iw != dock->geom.icon_px || ih != dock->geom.icon_px)) {
                cairo_scale(
                    cr,
                    (double)dock->geom.icon_px / (double)iw,
                    (double)dock->geom.icon_px / (double)ih
                );
            }
            cairo_set_source_surface(cr, it->icon_surf, 0.0, 0.0);
            cairo_paint(cr);
            cairo_restore(cr);
        }

        if (it->is_focused) {
            double pw = 12.0;
            double ph = 3.5;
            double px = sx + (sw - pw) * 0.5;
            double py = (double)dock->geom.pill_h - 6.5;
            mutara_add_rounded_rect_path(cr, px, py, pw, ph, 1.75);
            cairo_set_source_rgb(cr, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0);
            cairo_fill(cr);
        } else if (it->is_running) {
            double cx = sx + sw * 0.5;
            double cy = (double)dock->geom.pill_h - 4.8;
            cairo_set_source_rgba(cr, 203.0 / 255.0, 213.0 / 255.0, 225.0 / 255.0, 0.88);
            cairo_arc(cr, cx, cy, 2.1, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        }
    }

    return TRUE;
}

static gboolean on_tip_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    (void)widget;
    MutaraDock *dock = (MutaraDock *)user_data;
    bool composited = is_x11_composited(dock);
    double w = (double)(dock->tip_w > 0 ? dock->tip_w : 100);
    double h = (double)DOCK_TIP_H;

    cairo_save(cr);
    if (composited) {
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    }
    cairo_restore(cr);

    mutara_add_rounded_rect_path(cr, 0.5, 0.5, w - 1.0, h - 1.0, DOCK_TIP_RADIUS);
    if (dock->style == MUTARA_STYLE_GLASS) {
        cairo_set_source_rgba(cr, 17.0 / 255.0, 24.0 / 255.0, 39.0 / 255.0, 0.84);
    } else {
        cairo_set_source_rgba(cr, 17.0 / 255.0, 24.0 / 255.0, 39.0 / 255.0, 0.98);
    }
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgba(cr, 226.0 / 255.0, 232.0 / 255.0, 240.0 / 255.0, 0.30);
    cairo_stroke(cr);

    mutara_draw_pango_text(
        cr,
        "Inter Medium 9.5",
        dock->tip_text,
        8.0,
        h * 0.5,
        w - 16.0,
        PANGO_ALIGN_CENTER,
        true,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );
    return TRUE;
}

static gboolean on_dock_motion(GtkWidget *w, GdkEventMotion *ev, gpointer user_data) {
    (void)w;
    MutaraDock *dock = (MutaraDock *)user_data;
    dock->hovered = true;
    int hit = mutara_dock_hit_test_slot(&dock->geom, ev->x, ev->y);
    if (hit != dock->hovered_slot) {
        dock->hovered_slot = hit;
        if (hit >= 0 && !dock->menu_open) {
            show_tooltip_for_slot(dock, hit);
        } else {
            hide_tooltip(dock);
        }
        gtk_widget_queue_draw(dock->win);
    }
    return TRUE;
}

static gboolean on_dock_enter(GtkWidget *w, GdkEventCrossing *ev, gpointer user_data) {
    (void)w;
    MutaraDock *dock = (MutaraDock *)user_data;
    dock->hovered = true;
    int hit = mutara_dock_hit_test_slot(&dock->geom, ev->x, ev->y);
    if (hit != dock->hovered_slot) {
        dock->hovered_slot = hit;
        if (hit >= 0 && !dock->menu_open) {
            show_tooltip_for_slot(dock, hit);
        }
        gtk_widget_queue_draw(dock->win);
    }
    return FALSE;
}

static gboolean on_dock_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer user_data) {
    (void)w;
    if (ev && ev->detail == GDK_NOTIFY_INFERIOR) {
        return FALSE;
    }
    MutaraDock *dock = (MutaraDock *)user_data;
    dock->hovered = false;
    dock->hovered_slot = -1;
    hide_tooltip(dock);
    gtk_widget_queue_draw(dock->win);
    return FALSE;
}

static gboolean on_dock_button_press(GtkWidget *w, GdkEventButton *ev, gpointer user_data) {
    (void)w;
    MutaraDock *dock = (MutaraDock *)user_data;
    int hit = mutara_dock_hit_test_slot(&dock->geom, ev->x, ev->y);
    if (hit < 0 || hit >= dock->geom.total_count) {
        return TRUE;
    }
    const DockItem *it = &dock->slots[hit];
    if (ev->button == 3) {
        popup_slot_context_menu(dock, hit, ev);
        return TRUE;
    }
    if (ev->button != 1) {
        return TRUE;
    }

    hide_tooltip(dock);
    if (it->is_launchpad) {
        if (dock->on_launchpad_toggle) {
            dock->on_launchpad_toggle(dock->user_data);
        }
        return TRUE;
    }

    Display *dpy = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    if (it->is_running && it->primary_xid != None && dpy) {
        if (it->is_focused && !it->is_minimized) {
            XIconifyWindow(dpy, it->primary_xid, DefaultScreen(dpy));
            XSync(dpy, False);
        } else {
            MutaraWorkspaceInfo ws_info;
            if (it->primary_ws != 0xFFFFFFFFU &&
                mutara_x11_query_workspaces(dpy, &ws_info) &&
                (uint32_t)ws_info.current != it->primary_ws) {
                mutara_x11_switch_workspace(dpy, (int)it->primary_ws);
            }
            mutara_x11_activate_window(dpy, it->primary_xid);
        }
        dock->wm_dirty = true;
        refresh_dock_model_and_visibility(dock, dpy);
        return TRUE;
    }

    launch_dock_item_new_instance(dock, it);
    return TRUE;
}

static void on_dock_realize(GtkWidget *win, gpointer user_data) {
    (void)user_data;
    GdkWindow *gwin = gtk_widget_get_window(win);
    if (!gwin) {
        return;
    }
    Display *xdpy = GDK_WINDOW_XDISPLAY(gwin);
    Window xid = GDK_WINDOW_XID(gwin);
    if (!xdpy || xid == None) {
        return;
    }
    XClassHint ch;
    ch.res_name = (char *)"mutara-dock";
    ch.res_class = (char *)"Mutara-dock";
    XSetClassHint(xdpy, xid, &ch);

    Atom a_type = XInternAtom(xdpy, "_NET_WM_WINDOW_TYPE", False);
    Atom a_dock = XInternAtom(xdpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    XChangeProperty(
        xdpy, xid, a_type, XA_ATOM, 32, PropModeReplace, (const unsigned char *)&a_dock, 1
    );
    XFlush(xdpy);
}

MutaraDock *mutara_dock_create(
    MutaraDockLaunchpadToggleFn on_launchpad_toggle,
    MutaraDockIsObscuredFn is_obscured_cb,
    void *user_data
) {
    MutaraDock *dock = calloc(1, sizeof(*dock));
    if (!dock) {
        return NULL;
    }
    dock->hovered_slot = -1;
    dock->menu_slot = -1;
    dock->wm_dirty = true;
    dock->on_launchpad_toggle = on_launchpad_toggle;
    dock->is_obscured_cb = is_obscured_cb;
    dock->user_data = user_data;

    GtkWidget *win = gtk_window_new(GTK_WINDOW_POPUP);
    GdkScreen *screen = gtk_widget_get_screen(win);
    GdkVisual *rgba = screen ? gdk_screen_get_rgba_visual(screen) : NULL;
    if (rgba) {
        gtk_widget_set_visual(win, rgba);
    }
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_window_set_wmclass(GTK_WINDOW(win), "mutara-dock", "Mutara-dock");
    G_GNUC_END_IGNORE_DEPRECATIONS
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    gtk_window_set_accept_focus(GTK_WINDOW(win), FALSE);
    gtk_window_set_focus_on_map(GTK_WINDOW(win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(win), GDK_WINDOW_TYPE_HINT_DOCK);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(win), TRUE);
    gtk_widget_set_app_paintable(win, TRUE);
    gtk_widget_add_events(
        win,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
            GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK
    );
    g_signal_connect_after(win, "realize", G_CALLBACK(on_dock_realize), dock);
    g_signal_connect(win, "draw", G_CALLBACK(on_dock_draw), dock);
    g_signal_connect(win, "motion-notify-event", G_CALLBACK(on_dock_motion), dock);
    g_signal_connect(win, "enter-notify-event", G_CALLBACK(on_dock_enter), dock);
    g_signal_connect(win, "leave-notify-event", G_CALLBACK(on_dock_leave), dock);
    g_signal_connect(win, "button-press-event", G_CALLBACK(on_dock_button_press), dock);
    dock->win = win;

    GtkWidget *tip = gtk_window_new(GTK_WINDOW_POPUP);
    if (rgba) {
        gtk_widget_set_visual(tip, rgba);
    }
    gtk_window_set_decorated(GTK_WINDOW(tip), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(tip), FALSE);
    gtk_window_set_accept_focus(GTK_WINDOW(tip), FALSE);
    gtk_window_set_focus_on_map(GTK_WINDOW(tip), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(tip), GDK_WINDOW_TYPE_HINT_TOOLTIP);
    gtk_window_set_keep_above(GTK_WINDOW(tip), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(tip), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(tip), TRUE);
    gtk_widget_set_app_paintable(tip, TRUE);
    g_signal_connect(tip, "draw", G_CALLBACK(on_tip_draw), dock);
    dock->tip_win = tip;

    return dock;
}

void mutara_dock_destroy(MutaraDock *dock) {
    if (!dock) {
        return;
    }
    if (dock->poll_timer_id != 0) {
        g_source_remove(dock->poll_timer_id);
        dock->poll_timer_id = 0;
    }
    clear_unpinned_slots(dock);
    clear_pinned_items(dock);
    clear_icon_cache(dock);
    if (dock->raw_bg) {
        cairo_surface_destroy(dock->raw_bg);
        dock->raw_bg = NULL;
    }
    if (dock->blur_bg) {
        cairo_surface_destroy(dock->blur_bg);
        dock->blur_bg = NULL;
    }
    if (dock->ctx_menu) {
        gtk_widget_destroy(dock->ctx_menu);
        dock->ctx_menu = NULL;
    }
    if (dock->tip_win) {
        gtk_widget_destroy(dock->tip_win);
        dock->tip_win = NULL;
    }
    if (dock->win) {
        gtk_widget_destroy(dock->win);
        dock->win = NULL;
    }
    free(dock);
}

void mutara_dock_apply_config(
    MutaraDock *dock,
    Display *dpy,
    const MutaraEffectiveDesktopUi *eff_ui
) {
    if (!dock || !eff_ui) {
        return;
    }
    bool want_enabled = (eff_ui->desktop_layout == MUTARA_LAYOUT_MACOS_DOCK);
    bool style_changed = (dock->style != eff_ui->style || dock->ram_saver != eff_ui->ram_saver_active);
    dock->style = eff_ui->style;
    dock->ram_saver = eff_ui->ram_saver_active;
    dock->enabled = want_enabled;

    if (!want_enabled) {
        if (dock->poll_timer_id != 0) {
            g_source_remove(dock->poll_timer_id);
            dock->poll_timer_id = 0;
        }
        dock->hovered = false;
        dock->hovered_slot = -1;
        hide_tooltip(dock);
        if (dock->win && gtk_widget_get_visible(dock->win)) {
            gtk_widget_hide(dock->win);
        }
        return;
    }

    if (style_changed && dock->win && gtk_widget_get_visible(dock->win) && !is_x11_composited(dock)) {
        gtk_widget_hide(dock->win);
    }
    dock->wm_dirty = true;
    refresh_dock_model_and_visibility(dock, dpy);
    if (dock->poll_timer_id == 0 && !dock->preview_mode) {
        dock->poll_timer_id = g_timeout_add(DOCK_EDGE_POLL_MS, on_dock_poll_timer, dock);
    }
}

void mutara_dock_notify_wm_event(MutaraDock *dock, Display *dpy) {
    if (!dock || !dock->enabled || dock->preview_mode) {
        return;
    }
    dock->wm_dirty = true;
    refresh_dock_model_and_visibility(dock, dpy);
}

void mutara_dock_populate_preview_mock(MutaraDock *dock, MutaraVisualStyle style) {
    if (!dock) {
        return;
    }
    dock->preview_mode = true;
    dock->enabled = true;
    dock->style = style;
    dock->ram_saver = false;
    clear_unpinned_slots(dock);
    clear_pinned_items(dock);

    static const struct {
        const char *name;
        const char *icon;
        bool running;
        bool focused;
    } mocks[] = {
        {"Launchpad", "mutara-launchpad", false, false},
        {"Dolphin", "system-file-manager", true, false},
        {"Kitty", "utilities-terminal", true, true},
        {"Firefox", "web-browser", false, false},
        {"App Center", "mutara-app-center", false, false},
        {"Control Center", "mutara-control-center", true, false},
    };
    int n_pin = (int)(sizeof(mocks) / sizeof(mocks[0]));
    for (int i = 0; i < n_pin; i++) {
        DockItem *dst = &dock->pinned[i];
        memset(dst, 0, sizeof(*dst));
        dst->is_pinned = true;
        dst->is_launchpad = (i == 0);
        snprintf(dst->name, sizeof(dst->name), "%s", mocks[i].name);
        dst->icon_surf = load_desktop_icon_surface(NULL, mocks[i].icon, dst->name, i);
        dst->is_running = mocks[i].running;
        dst->is_focused = mocks[i].focused;
        dock->slots[i] = *dst;
    }
    dock->pinned_count = n_pin;

    /* Add 1 unpinned active app after divider */
    DockItem *unp = &dock->slots[n_pin];
    memset(unp, 0, sizeof(*unp));
    unp->is_pinned = false;
    snprintf(unp->name, sizeof(unp->name), "Mutara Remote");
    unp->icon_surf = load_desktop_icon_surface(NULL, "mutara-remote", unp->name, n_pin);
    unp->is_running = true;
    dock->unpinned_count = 1;
    dock->hovered_slot = 2; /* Highlight Kitty with hover lift & tooltip */

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    mutara_dock_compute_geometry(
        mon.x, mon.y, mon.width, mon.height, dock->pinned_count, dock->unpinned_count, &dock->geom
    );

    bool composited = is_x11_composited(dock);
    if (!composited && style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(),
            dock->geom.pill_x,
            dock->geom.pill_y,
            dock->geom.pill_w,
            dock->geom.pill_h,
            &dock->raw_bg,
            &dock->blur_bg
        );
    }

    gtk_widget_set_size_request(dock->win, dock->geom.pill_w, dock->geom.pill_h);
    gtk_window_resize(GTK_WINDOW(dock->win), dock->geom.pill_w, dock->geom.pill_h);
    gtk_window_move(GTK_WINDOW(dock->win), dock->geom.pill_x, dock->geom.pill_y);
    gtk_widget_show_all(dock->win);
    on_dock_realize(dock->win, dock);
    apply_dock_window_shape(
        dock->win, dock->geom.pill_w, dock->geom.pill_h, MUTARA_DOCK_RADIUS, composited
    );
    if (gtk_widget_get_window(dock->win)) {
        gdk_window_move_resize(
            gtk_widget_get_window(dock->win),
            dock->geom.pill_x,
            dock->geom.pill_y,
            dock->geom.pill_w,
            dock->geom.pill_h
        );
        gdk_window_raise(gtk_widget_get_window(dock->win));
    }
    show_tooltip_for_slot(dock, dock->hovered_slot);
}

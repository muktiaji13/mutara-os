/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_X11_WINDOWS_H
#define MUTARA_X11_WINDOWS_H

#include "config_ui.h"
#include <X11/Xlib.h>
#include <cairo/cairo.h>
#include <gdk/gdk.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUTARA_GLASS_PAD 6
#define MUTARA_BLUR_RADIUS 5
#define MUTARA_BLUR_PASSES 2

#define MUTARA_MAX_WORKSPACES 16
#define MUTARA_MAX_SWITCHER_WINDOWS 32
#define MUTARA_PREVIEW_W 208
#define MUTARA_PREVIEW_H 118
#define MUTARA_SNAPSHOT_CACHE_SLOTS 12

typedef struct {
    int count;
    int current;
    char names[MUTARA_MAX_WORKSPACES][64];
} MutaraWorkspaceInfo;

typedef struct {
    Window xid;
    uint32_t desktop;
    bool is_minimized;
    int x;
    int y;
    int w;
    int h;
    char title[256];
    char wm_class[128];
    cairo_surface_t *icon;
} MutaraWindowItem;

typedef struct {
    Window xid;
    uint64_t stamp;
    cairo_surface_t *surface;
} MutaraSnapshotSlot;

typedef struct {
    MutaraSnapshotSlot slots[MUTARA_SNAPSHOT_CACHE_SLOTS];
    uint64_t next_stamp;
} MutaraSnapshotCache;

bool mutara_x11_query_workspaces(Display *dpy, MutaraWorkspaceInfo *out_ws);
void mutara_x11_switch_workspace(Display *dpy, int ws_index);
void mutara_x11_activate_window(Display *dpy, Window xid);

/* Pass filter_ws >= 0 for single workspace, or -1 for all eligible workspaces. */
int mutara_x11_query_windows(
    Display *dpy,
    int filter_ws,
    MutaraWindowItem *out_items,
    int max_items,
    bool load_icons
);
cairo_surface_t *mutara_x11_load_single_window_icon(
    Display *dpy,
    Window win,
    const char *wm_class,
    int target_size
);
void mutara_x11_free_window_items(MutaraWindowItem *items, int count);

bool mutara_x11_has_composite(Display *dpy);
cairo_surface_t *mutara_x11_capture_window_preview(
    Display *dpy,
    Window xid,
    int dst_w,
    int dst_h
);

void mutara_snapshot_cache_store(
    MutaraSnapshotCache *cache,
    Window xid,
    cairo_surface_t *surf
);
cairo_surface_t *mutara_snapshot_cache_lookup(const MutaraSnapshotCache *cache, Window xid);
void mutara_snapshot_cache_prune(
    MutaraSnapshotCache *cache,
    const MutaraWindowItem *live_items,
    int live_count
);
void mutara_snapshot_cache_clear(MutaraSnapshotCache *cache);

/* Shared Solid/Frosted Surface Rendering Helpers */
cairo_pattern_t *mutara_get_frost_grain_pattern(void);
void mutara_add_rounded_rect_path(cairo_t *cr, double x, double y, double w, double h, double r);
void mutara_draw_pango_text(
    cairo_t *cr,
    const char *font_desc_str,
    const char *text,
    double x,
    double y,
    double max_w,
    PangoAlignment align,
    bool single_line_ellipsize,
    double red,
    double grn,
    double blu
);
void mutara_get_active_monitor_geometry(GdkRectangle *out_geom);
void mutara_capture_frosted_backdrop(
    GdkDisplay *gdisp,
    int x,
    int y,
    int w,
    int h,
    cairo_surface_t **out_raw,
    cairo_surface_t **out_blur
);
void mutara_paint_surface_card(
    GtkWidget *widget,
    cairo_t *cr,
    MutaraVisualStyle style,
    int card_w,
    int card_h,
    double radius,
    cairo_surface_t *raw_bg,
    cairo_surface_t *blur_bg,
    double active_ratio,
    bool accent_glow
);
void mutara_apply_rounded_window_shape(GtkWidget *win, int card_w, int card_h, double radius);

#ifdef __cplusplus
}
#endif

#endif

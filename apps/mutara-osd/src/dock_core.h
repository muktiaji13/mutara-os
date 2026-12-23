/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_DOCK_CORE_H
#define MUTARA_DOCK_CORE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUTARA_DOCK_BOTTOM_GAP 12
#define MUTARA_DOCK_PILL_HEIGHT 62
#define MUTARA_DOCK_RADIUS 12.0
#define MUTARA_DOCK_ICON_PX 44
#define MUTARA_DOCK_SLOT_W 54
#define MUTARA_DOCK_SIDE_PAD 12
#define MUTARA_DOCK_DIVIDER_W 14
#define MUTARA_DOCK_MAX_ITEMS 20

typedef struct {
    int pill_x;
    int pill_y;
    int pill_w;
    int pill_h;
    int pinned_count;
    int unpinned_count;
    int total_count;
    int divider_x;
    int slot_x[MUTARA_DOCK_MAX_ITEMS];
    int slot_w;
    int icon_px;
} MutaraDockGeometry;

void mutara_dock_compute_geometry(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    int pinned_count,
    int unpinned_count,
    MutaraDockGeometry *out
);

int mutara_dock_hit_test_slot(const MutaraDockGeometry *geom, double local_x, double local_y);

bool mutara_dock_parse_dockitem(
    const char *ini_text,
    char *out_desktop_path,
    size_t path_cap,
    char *out_desktop_id,
    size_t id_cap
);

bool mutara_dock_matches_wm_class(
    const char *desktop_id,
    const char *exec_cmd,
    const char *startup_wm_class,
    const char *win_wm_class
);

bool mutara_dock_should_autohide(
    const MutaraDockGeometry *geom,
    int win_x,
    int win_y,
    int win_w,
    int win_h,
    bool win_minimized,
    bool dock_hovered
);

bool mutara_dock_pointer_in_reveal_edge(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    const MutaraDockGeometry *geom,
    int ptr_x,
    int ptr_y
);

#ifdef __cplusplus
}
#endif

#endif

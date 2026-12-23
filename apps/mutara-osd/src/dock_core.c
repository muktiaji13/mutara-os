/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "dock_core.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static bool eq_icase(const char *a, const char *b) {
    if (!a || !b || a[0] == '\0' || b[0] == '\0') {
        return false;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool contains_token_icase(const char *hay, const char *needle) {
    if (!hay || !needle || hay[0] == '\0' || needle[0] == '\0') {
        return false;
    }
    size_t nlen = strlen(needle);
    if (nlen < 3) {
        return eq_icase(hay, needle);
    }
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

void mutara_dock_compute_geometry(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    int pinned_count,
    int unpinned_count,
    MutaraDockGeometry *out
) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (pinned_count < 0) {
        pinned_count = 0;
    }
    if (unpinned_count < 0) {
        unpinned_count = 0;
    }
    if (pinned_count > MUTARA_DOCK_MAX_ITEMS) {
        pinned_count = MUTARA_DOCK_MAX_ITEMS;
    }
    if (pinned_count + unpinned_count > MUTARA_DOCK_MAX_ITEMS) {
        unpinned_count = MUTARA_DOCK_MAX_ITEMS - pinned_count;
    }

    int total = pinned_count + unpinned_count;
    int slot_w = MUTARA_DOCK_SLOT_W;
    int icon_px = MUTARA_DOCK_ICON_PX;
    bool has_div = (pinned_count > 0 && unpinned_count > 0);
    int div_w = has_div ? MUTARA_DOCK_DIVIDER_W : 0;

    int max_pill_w = mon_w > 120 ? (mon_w - 32) : 320;
    int pill_w = MUTARA_DOCK_SIDE_PAD * 2 + total * slot_w + div_w;
    if (total > 0 && pill_w > max_pill_w) {
        slot_w = (max_pill_w - MUTARA_DOCK_SIDE_PAD * 2 - div_w) / total;
        if (slot_w < 38) {
            slot_w = 38;
        }
        icon_px = slot_w - 10;
        if (icon_px < 28) {
            icon_px = 28;
        }
        pill_w = MUTARA_DOCK_SIDE_PAD * 2 + total * slot_w + div_w;
    }
    if (pill_w < 76) {
        pill_w = 76;
    }

    out->pinned_count = pinned_count;
    out->unpinned_count = unpinned_count;
    out->total_count = total;
    out->slot_w = slot_w;
    out->icon_px = icon_px;
    out->pill_w = pill_w;
    out->pill_h = MUTARA_DOCK_PILL_HEIGHT;
    out->pill_x = mon_x + (mon_w - pill_w) / 2;
    out->pill_y = mon_y + mon_h - out->pill_h - MUTARA_DOCK_BOTTOM_GAP;
    out->divider_x = -1;

    int x = MUTARA_DOCK_SIDE_PAD;
    for (int i = 0; i < pinned_count; i++) {
        out->slot_x[i] = x;
        x += slot_w;
    }
    if (has_div) {
        out->divider_x = x + div_w / 2;
        x += div_w;
    }
    for (int i = 0; i < unpinned_count; i++) {
        out->slot_x[pinned_count + i] = x;
        x += slot_w;
    }
}

int mutara_dock_hit_test_slot(const MutaraDockGeometry *geom, double local_x, double local_y) {
    if (!geom || local_y < 0.0 || local_y > (double)geom->pill_h) {
        return -1;
    }
    for (int i = 0; i < geom->total_count; i++) {
        double sx = (double)geom->slot_x[i];
        if (local_x >= sx && local_x < sx + (double)geom->slot_w) {
            return i;
        }
    }
    return -1;
}

bool mutara_dock_parse_dockitem(
    const char *ini_text,
    char *out_desktop_path,
    size_t path_cap,
    char *out_desktop_id,
    size_t id_cap
) {
    if (!ini_text || !out_desktop_path || path_cap < 2 || !out_desktop_id || id_cap < 2) {
        return false;
    }
    out_desktop_path[0] = '\0';
    out_desktop_id[0] = '\0';

    const char *p = ini_text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        while (len > 0 && isspace((unsigned char)*p)) {
            p++;
            len--;
        }
        while (len > 0 && isspace((unsigned char)p[len - 1])) {
            len--;
        }
        if (len > 9 && strncmp(p, "Launcher=", 9) == 0) {
            const char *uri = p + 9;
            size_t ulen = len - 9;
            if (ulen > 8 && strncmp(uri, "file:///", 8) == 0) {
                const char *fpath = uri + 7;
                size_t flen = ulen - 7;
                if (flen >= path_cap) {
                    return false;
                }
                memcpy(out_desktop_path, fpath, flen);
                out_desktop_path[flen] = '\0';
                const char *slash = strrchr(out_desktop_path, '/');
                const char *base = slash ? (slash + 1) : out_desktop_path;
                if (base[0] == '\0' || strlen(base) >= id_cap) {
                    out_desktop_path[0] = '\0';
                    return false;
                }
                snprintf(out_desktop_id, id_cap, "%s", base);
                return true;
            }
            return false;
        }
        if (!eol) {
            break;
        }
        p = eol + 1;
    }
    return false;
}

static void extract_exec_basename(const char *exec_cmd, char *out, size_t cap) {
    out[0] = '\0';
    if (!exec_cmd || cap < 2) {
        return;
    }
    while (*exec_cmd && isspace((unsigned char)*exec_cmd)) {
        exec_cmd++;
    }
    if (*exec_cmd == '"' || *exec_cmd == '\'') {
        char q = *exec_cmd++;
        const char *end = strchr(exec_cmd, q);
        size_t len = end ? (size_t)(end - exec_cmd) : strlen(exec_cmd);
        char tok[256];
        if (len >= sizeof(tok)) {
            len = sizeof(tok) - 1;
        }
        memcpy(tok, exec_cmd, len);
        tok[len] = '\0';
        const char *sl = strrchr(tok, '/');
        snprintf(out, cap, "%.*s", (int)(cap - 1), sl ? (sl + 1) : tok);
        return;
    }
    size_t len = 0;
    while (exec_cmd[len] && !isspace((unsigned char)exec_cmd[len])) {
        len++;
    }
    char tok[256];
    if (len >= sizeof(tok)) {
        len = sizeof(tok) - 1;
    }
    memcpy(tok, exec_cmd, len);
    tok[len] = '\0';
    const char *sl = strrchr(tok, '/');
    snprintf(out, cap, "%.*s", (int)(cap - 1), sl ? (sl + 1) : tok);
}

bool mutara_dock_matches_wm_class(
    const char *desktop_id,
    const char *exec_cmd,
    const char *startup_wm_class,
    const char *win_wm_class
) {
    if (!win_wm_class || win_wm_class[0] == '\0') {
        return false;
    }
    if (startup_wm_class && startup_wm_class[0] != '\0' &&
        eq_icase(startup_wm_class, win_wm_class)) {
        return true;
    }

    char stem[128] = {0};
    if (desktop_id && desktop_id[0] != '\0') {
        snprintf(stem, sizeof(stem), "%s", desktop_id);
        size_t slen = strlen(stem);
        if (slen > 8 && eq_icase(stem + slen - 8, ".desktop")) {
            stem[slen - 8] = '\0';
        }
        if (eq_icase(stem, win_wm_class)) {
            return true;
        }
        const char *last_dot = strrchr(stem, '.');
        if (last_dot && last_dot[1] != '\0' && eq_icase(last_dot + 1, win_wm_class)) {
            return true;
        }
    }

    char exec_base[128] = {0};
    extract_exec_basename(exec_cmd, exec_base, sizeof(exec_base));
    if (exec_base[0] != '\0') {
        if (eq_icase(exec_base, win_wm_class)) {
            return true;
        }
        if (contains_token_icase(win_wm_class, exec_base) ||
            contains_token_icase(exec_base, win_wm_class)) {
            return true;
        }
    }
    return false;
}

bool mutara_dock_should_autohide(
    const MutaraDockGeometry *geom,
    int win_x,
    int win_y,
    int win_w,
    int win_h,
    bool win_minimized,
    bool dock_hovered
) {
    if (!geom || win_minimized || dock_hovered || win_w <= 0 || win_h <= 0) {
        return false;
    }
    int dz_x0 = geom->pill_x - 6;
    int dz_y0 = geom->pill_y - 4;
    int dz_x1 = geom->pill_x + geom->pill_w + 6;
    int dz_y1 = geom->pill_y + geom->pill_h + MUTARA_DOCK_BOTTOM_GAP + 4;

    int wx1 = win_x + win_w;
    int wy1 = win_y + win_h;
    return (win_x < dz_x1) && (wx1 > dz_x0) && (win_y < dz_y1) && (wy1 > dz_y0);
}

bool mutara_dock_pointer_in_reveal_edge(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    const MutaraDockGeometry *geom,
    int ptr_x,
    int ptr_y
) {
    if (!geom) {
        return false;
    }
    int bottom_y = mon_y + mon_h;
    if (ptr_y < bottom_y - 3 || ptr_y > bottom_y + 2) {
        return false;
    }
    int rx0 = geom->pill_x - 36;
    int rx1 = geom->pill_x + geom->pill_w + 36;
    if (rx0 < mon_x) {
        rx0 = mon_x;
    }
    if (rx1 > mon_x + mon_w) {
        rx1 = mon_x + mon_w;
    }
    return ptr_x >= rx0 && ptr_x <= rx1;
}

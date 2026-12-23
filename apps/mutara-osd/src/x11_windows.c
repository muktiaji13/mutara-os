/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "x11_windows.h"
#include "osd_core.h"

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xrender.h>
#include <ctype.h>
#include <gdk/gdk.h>
#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile int g_x11_error_caught = 0;

static int mutara_x11_trap_handler(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    g_x11_error_caught = 1;
    return 0;
}

typedef int (*MutaraX11ErrFn)(Display *, XErrorEvent *);

static MutaraX11ErrFn push_x11_trap(Display *dpy) {
    XSync(dpy, False);
    g_x11_error_caught = 0;
    return XSetErrorHandler(mutara_x11_trap_handler);
}

static int pop_x11_trap(Display *dpy, MutaraX11ErrFn prev) {
    XSync(dpy, False);
    XSetErrorHandler(prev);
    return g_x11_error_caught;
}

static bool get_cardinal_prop(Display *dpy, Window win, Atom prop_atom, uint32_t *out_val) {
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(
            dpy,
            win,
            prop_atom,
            0,
            1,
            False,
            XA_CARDINAL,
            &actual_type,
            &actual_fmt,
            &nitems,
            &bytes_after,
            &data
        ) == Success &&
        data && actual_fmt == 32 && nitems >= 1) {
        *out_val = (uint32_t)(*(const unsigned long *)data);
        XFree(data);
        return true;
    }
    if (data) {
        XFree(data);
    }
    return false;
}

static bool read_utf8_or_text_title(Display *dpy, Window win, char *out, size_t cap) {
    if (!out || cap == 0) {
        return false;
    }
    out[0] = '\0';
    Atom net_wm_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom utf8_str = XInternAtom(dpy, "UTF8_STRING", False);

    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(
            dpy,
            win,
            net_wm_name,
            0,
            256,
            False,
            utf8_str,
            &actual_type,
            &actual_fmt,
            &nitems,
            &bytes_after,
            &data
        ) == Success &&
        data && nitems > 0) {
        snprintf(out, cap, "%.*s", (int)nitems, (const char *)data);
        XFree(data);
        return out[0] != '\0';
    }
    if (data) {
        XFree(data);
        data = NULL;
    }

    char *wm_name = NULL;
    if (XFetchName(dpy, win, &wm_name) && wm_name) {
        snprintf(out, cap, "%s", wm_name);
        XFree(wm_name);
        return out[0] != '\0';
    }
    return false;
}

static void read_wm_class_name(Display *dpy, Window win, char *out, size_t cap) {
    out[0] = '\0';
    XClassHint hint;
    memset(&hint, 0, sizeof(hint));
    if (XGetClassHint(dpy, win, &hint)) {
        const char *chosen = (hint.res_class && hint.res_class[0]) ? hint.res_class : hint.res_name;
        if (chosen && chosen[0]) {
            snprintf(out, cap, "%s", chosen);
        }
        if (hint.res_name) {
            XFree(hint.res_name);
        }
        if (hint.res_class) {
            XFree(hint.res_class);
        }
    }
}

static cairo_surface_t *load_net_wm_icon_surface(Display *dpy, Window win, int target_size) {
    Atom net_icon = XInternAtom(dpy, "_NET_WM_ICON", False);
    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *raw = NULL;
    if (XGetWindowProperty(
            dpy,
            win,
            net_icon,
            0,
            262144,
            False,
            XA_CARDINAL,
            &actual_type,
            &actual_fmt,
            &nitems,
            &bytes_after,
            &raw
        ) != Success ||
        !raw || actual_fmt != 32 || nitems < 3) {
        if (raw) {
            XFree(raw);
        }
        return NULL;
    }

    const unsigned long *words = (const unsigned long *)raw;
    unsigned long idx = 0;
    unsigned long best_idx = 0;
    int best_w = 0, best_h = 0, best_score = 999999;

    while (idx + 2 <= nitems) {
        unsigned long w = words[idx];
        unsigned long h = words[idx + 1];
        if (w == 0 || h == 0 || w > 512 || h > 512) {
            break;
        }
        unsigned long px_count = w * h;
        if (idx + 2 + px_count > nitems) {
            break;
        }
        int diff = (int)w - target_size;
        int score = (diff >= 0) ? diff : (target_size - (int)w + 200);
        if (score < best_score) {
            best_score = score;
            best_idx = idx + 2;
            best_w = (int)w;
            best_h = (int)h;
        }
        idx += 2 + px_count;
    }

    cairo_surface_t *res = NULL;
    if (best_w > 0 && best_h > 0) {
        cairo_surface_t *src = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, best_w, best_h);
        if (cairo_surface_status(src) == CAIRO_STATUS_SUCCESS) {
            uint8_t *dst_bytes = cairo_image_surface_get_data(src);
            int stride = cairo_image_surface_get_stride(src);
            for (int y = 0; y < best_h; y++) {
                uint32_t *row = (uint32_t *)(dst_bytes + (size_t)y * (size_t)stride);
                for (int x = 0; x < best_w; x++) {
                    uint32_t argb = (uint32_t)words[best_idx + (size_t)y * (size_t)best_w + (size_t)x];
                    uint32_t a = (argb >> 24) & 0xFFU;
                    uint32_t r = (argb >> 16) & 0xFFU;
                    uint32_t g = (argb >> 8) & 0xFFU;
                    uint32_t b = argb & 0xFFU;
                    /* Cairo ARGB32 uses premultiplied alpha */
                    uint32_t pr = (r * a + 127U) / 255U;
                    uint32_t pg = (g * a + 127U) / 255U;
                    uint32_t pb = (b * a + 127U) / 255U;
                    row[x] = (a << 24) | (pr << 16) | (pg << 8) | pb;
                }
            }
            cairo_surface_mark_dirty(src);
            res = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, target_size, target_size);
            if (cairo_surface_status(res) == CAIRO_STATUS_SUCCESS) {
                cairo_t *cr = cairo_create(res);
                cairo_scale(
                    cr, (double)target_size / (double)best_w, (double)target_size / (double)best_h
                );
                cairo_set_source_surface(cr, src, 0.0, 0.0);
                cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
                cairo_paint(cr);
                cairo_destroy(cr);
            } else {
                cairo_surface_destroy(res);
                res = NULL;
            }
        }
        cairo_surface_destroy(src);
    }
    XFree(raw);
    return res;
}

static cairo_surface_t *load_gtk_theme_icon_surface(const char *wm_class, int target_size) {
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    if (!theme) {
        return NULL;
    }
    char lower[128] = {0};
    if (wm_class && wm_class[0]) {
        size_t i = 0;
        for (; wm_class[i] && i + 1 < sizeof(lower); i++) {
            lower[i] = (char)tolower((unsigned char)wm_class[i]);
        }
    }
    const char *candidates[4] = {
        (lower[0] != '\0') ? lower : NULL,
        (wm_class && wm_class[0]) ? wm_class : NULL,
        "application-x-executable",
        "window"
    };
    GdkPixbuf *pb = NULL;
    for (int i = 0; i < 4; i++) {
        if (!candidates[i]) {
            continue;
        }
        pb = gtk_icon_theme_load_icon(theme, candidates[i], target_size, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
        if (pb) {
            break;
        }
    }
    if (!pb) {
        return NULL;
    }
    cairo_surface_t *surf = gdk_cairo_surface_create_from_pixbuf(pb, 1, NULL);
    g_object_unref(pb);
    return surf;
}

bool mutara_x11_query_workspaces(Display *dpy, MutaraWorkspaceInfo *out_ws) {
    if (!dpy || !out_ws) {
        return false;
    }
    memset(out_ws, 0, sizeof(*out_ws));
    Window root = DefaultRootWindow(dpy);
    Atom a_num = XInternAtom(dpy, "_NET_NUMBER_OF_DESKTOPS", False);
    Atom a_cur = XInternAtom(dpy, "_NET_CURRENT_DESKTOP", False);
    Atom a_names = XInternAtom(dpy, "_NET_DESKTOP_NAMES", False);
    Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);

    uint32_t num = 4;
    uint32_t cur = 0;
    (void)get_cardinal_prop(dpy, root, a_num, &num);
    (void)get_cardinal_prop(dpy, root, a_cur, &cur);
    if (num < 1) {
        num = 1;
    }
    if (num > MUTARA_MAX_WORKSPACES) {
        num = MUTARA_MAX_WORKSPACES;
    }
    if (cur >= num) {
        cur = 0;
    }
    out_ws->count = (int)num;
    out_ws->current = (int)cur;
    for (int i = 0; i < out_ws->count; i++) {
        snprintf(out_ws->names[i], sizeof(out_ws->names[i]), "Workspace %d", i + 1);
    }

    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *raw = NULL;
    if (XGetWindowProperty(
            dpy, root, a_names, 0, 1024, False, utf8, &actual_type, &actual_fmt,
            &nitems, &bytes_after, &raw
        ) == Success &&
        raw && nitems > 0) {
        int idx = 0;
        unsigned long pos = 0;
        while (pos < nitems && idx < out_ws->count) {
            const char *s = (const char *)(raw + pos);
            size_t len = strlen(s);
            if (len > 0 && !(len == 1 && s[0] >= '1' && s[0] <= '9')) {
                snprintf(out_ws->names[idx], sizeof(out_ws->names[idx]), "%s", s);
            }
            pos += (unsigned long)len + 1UL;
            idx++;
        }
    }
    if (raw) {
        XFree(raw);
    }
    return true;
}

void mutara_x11_switch_workspace(Display *dpy, int ws_index) {
    if (!dpy || ws_index < 0) {
        return;
    }
    Window root = DefaultRootWindow(dpy);
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.send_event = True;
    ev.xclient.window = root;
    ev.xclient.message_type = XInternAtom(dpy, "_NET_CURRENT_DESKTOP", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = (long)ws_index;
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XSync(dpy, False);
}

void mutara_x11_activate_window(Display *dpy, Window xid) {
    if (!dpy || xid == None) {
        return;
    }
    Window root = DefaultRootWindow(dpy);
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.send_event = True;
    ev.xclient.window = xid;
    ev.xclient.message_type = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 2L; /* Source indication: pager / switcher */
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XSync(dpy, False);
}

static bool window_is_filtered_out(
    Display *dpy,
    Window win,
    bool *out_minimized
) {
    *out_minimized = false;
    Atom a_type = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    Atom a_state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom a_dock = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    Atom a_desk = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    Atom a_notif = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_NOTIFICATION", False);
    Atom a_tip = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_TOOLTIP", False);
    Atom a_splash = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_SPLASH", False);
    Atom a_combo = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_COMBO", False);
    Atom a_dnd = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DND", False);
    Atom a_skip_tb = XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False);
    Atom a_skip_pg = XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False);
    Atom a_hidden = XInternAtom(dpy, "_NET_WM_STATE_HIDDEN", False);

    bool special = false;
    bool skip_tb = false;
    bool skip_pg = false;

    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *raw = NULL;
    if (XGetWindowProperty(
            dpy, win, a_type, 0, 16, False, XA_ATOM, &actual_type, &actual_fmt,
            &nitems, &bytes_after, &raw
        ) == Success &&
        raw && actual_fmt == 32) {
        const Atom *atoms = (const Atom *)raw;
        for (unsigned long i = 0; i < nitems; i++) {
            Atom at = atoms[i];
            if (at == a_dock || at == a_desk || at == a_notif || at == a_tip ||
                at == a_splash || at == a_combo || at == a_dnd) {
                special = true;
            }
        }
    }
    if (raw) {
        XFree(raw);
        raw = NULL;
    }

    if (XGetWindowProperty(
            dpy, win, a_state, 0, 32, False, XA_ATOM, &actual_type, &actual_fmt,
            &nitems, &bytes_after, &raw
        ) == Success &&
        raw && actual_fmt == 32) {
        const Atom *atoms = (const Atom *)raw;
        for (unsigned long i = 0; i < nitems; i++) {
            if (atoms[i] == a_skip_tb) {
                skip_tb = true;
            } else if (atoms[i] == a_skip_pg) {
                skip_pg = true;
            } else if (atoms[i] == a_hidden) {
                *out_minimized = true;
            }
        }
    }
    if (raw) {
        XFree(raw);
    }
    return special || skip_tb || skip_pg;
}

int mutara_x11_query_windows(
    Display *dpy,
    int filter_ws,
    MutaraWindowItem *out_items,
    int max_items,
    bool load_icons
) {
    if (!dpy || !out_items || max_items <= 0) {
        return 0;
    }
    Window root = DefaultRootWindow(dpy);
    Atom a_stack = XInternAtom(dpy, "_NET_CLIENT_LIST_STACKING", False);
    Atom a_list = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
    Atom a_desk = XInternAtom(dpy, "_NET_WM_DESKTOP", False);

    Atom actual_type = None;
    int actual_fmt = 0;
    unsigned long nitems = 0, bytes_after = 0;
    unsigned char *raw = NULL;
    if (XGetWindowProperty(
            dpy, root, a_stack, 0, 1024, False, XA_WINDOW, &actual_type, &actual_fmt,
            &nitems, &bytes_after, &raw
        ) != Success ||
        !raw || nitems == 0) {
        if (raw) {
            XFree(raw);
            raw = NULL;
        }
        if (XGetWindowProperty(
                dpy, root, a_list, 0, 1024, False, XA_WINDOW, &actual_type, &actual_fmt,
                &nitems, &bytes_after, &raw
            ) != Success ||
            !raw || nitems == 0) {
            if (raw) {
                XFree(raw);
            }
            return 0;
        }
    }

    const Window *wins = (const Window *)raw;
    int out_count = 0;
    MutaraX11ErrFn prev = push_x11_trap(dpy);

    /* Iterate reverse of stacking order so MRU top window comes first */
    for (long i = (long)nitems - 1; i >= 0 && out_count < max_items; i--) {
        Window w = wins[i];
        uint32_t win_ws = 0xFFFFFFFFU;
        (void)get_cardinal_prop(dpy, w, a_desk, &win_ws);

        bool minimized = false;
        bool special_or_skip = window_is_filtered_out(dpy, w, &minimized);
        if (filter_ws >= 0) {
            if (!mutara_switcher_window_eligible(
                    win_ws, (uint32_t)filter_ws, special_or_skip, false, false
                )) {
                continue;
            }
        } else if (special_or_skip) {
            continue;
        }

        MutaraWindowItem item;
        memset(&item, 0, sizeof(item));
        item.xid = w;
        item.desktop = win_ws;
        item.is_minimized = minimized;

        XWindowAttributes attr;
        if (XGetWindowAttributes(dpy, w, &attr)) {
            Window child = None;
            int tx = attr.x, ty = attr.y;
            XTranslateCoordinates(dpy, w, root, 0, 0, &tx, &ty, &child);
            item.x = tx;
            item.y = ty;
            item.w = attr.width;
            item.h = attr.height;
        }

        read_wm_class_name(dpy, w, item.wm_class, sizeof(item.wm_class));
        if (!read_utf8_or_text_title(dpy, w, item.title, sizeof(item.title))) {
            snprintf(
                item.title,
                sizeof(item.title),
                "%s",
                item.wm_class[0] ? item.wm_class : "Window"
            );
        }

        if (load_icons) {
            item.icon = load_net_wm_icon_surface(dpy, w, 48);
            if (!item.icon) {
                item.icon = load_gtk_theme_icon_surface(item.wm_class, 48);
            }
        }
        out_items[out_count++] = item;
    }

    pop_x11_trap(dpy, prev);
    XFree(raw);
    return out_count;
}

void mutara_x11_free_window_items(MutaraWindowItem *items, int count) {
    if (!items) {
        return;
    }
    for (int i = 0; i < count; i++) {
        if (items[i].icon) {
            cairo_surface_destroy(items[i].icon);
            items[i].icon = NULL;
        }
    }
}

bool mutara_x11_has_composite(Display *dpy) {
    if (!dpy) {
        return false;
    }
    int ev = 0, err = 0;
    return XCompositeQueryExtension(dpy, &ev, &err) != 0;
}

cairo_surface_t *mutara_x11_capture_window_preview(
    Display *dpy,
    Window xid,
    int dst_w,
    int dst_h
) {
    if (!dpy || xid == None || dst_w <= 0 || dst_h <= 0 || !mutara_x11_has_composite(dpy)) {
        return NULL;
    }

    MutaraX11ErrFn prev = push_x11_trap(dpy);
    XWindowAttributes attr;
    memset(&attr, 0, sizeof(attr));
    if (!XGetWindowAttributes(dpy, xid, &attr) || attr.map_state != IsViewable ||
        attr.width <= 0 || attr.height <= 0) {
        pop_x11_trap(dpy, prev);
        return NULL;
    }

    Pixmap src_pix = XCompositeNameWindowPixmap(dpy, xid);
    if (g_x11_error_caught || src_pix == None) {
        pop_x11_trap(dpy, prev);
        return NULL;
    }

    XRenderPictFormat *src_fmt = XRenderFindVisualFormat(dpy, attr.visual);
    XRenderPictFormat *dst_fmt = XRenderFindStandardFormat(dpy, PictStandardARGB32);
    if (!src_fmt || !dst_fmt) {
        XFreePixmap(dpy, src_pix);
        pop_x11_trap(dpy, prev);
        return NULL;
    }

    XRenderPictureAttributes pa;
    memset(&pa, 0, sizeof(pa));
    Picture src_pic = XRenderCreatePicture(dpy, src_pix, src_fmt, 0, &pa);
    Pixmap dst_pix = XCreatePixmap(dpy, DefaultRootWindow(dpy), (unsigned)dst_w, (unsigned)dst_h, 32);
    Picture dst_pic = XRenderCreatePicture(dpy, dst_pix, dst_fmt, 0, &pa);

    XTransform xf;
    memset(&xf, 0, sizeof(xf));
    double sx = (double)attr.width / (double)dst_w;
    double sy = (double)attr.height / (double)dst_h;
    xf.matrix[0][0] = XDoubleToFixed(sx);
    xf.matrix[1][1] = XDoubleToFixed(sy);
    xf.matrix[2][2] = XDoubleToFixed(1.0);
    XRenderSetPictureTransform(dpy, src_pic, &xf);
    XRenderSetPictureFilter(dpy, src_pic, FilterBilinear, NULL, 0);
    XRenderComposite(
        dpy, PictOpSrc, src_pic, None, dst_pic, 0, 0, 0, 0, 0, 0, (unsigned)dst_w, (unsigned)dst_h
    );

    XImage *img = XGetImage(
        dpy, dst_pix, 0, 0, (unsigned)dst_w, (unsigned)dst_h, AllPlanes, ZPixmap
    );

    XRenderFreePicture(dpy, dst_pic);
    XFreePixmap(dpy, dst_pix);
    XRenderFreePicture(dpy, src_pic);
    XFreePixmap(dpy, src_pix);

    int err = pop_x11_trap(dpy, prev);
    if (err || !img) {
        if (img) {
            XDestroyImage(img);
        }
        return NULL;
    }

    cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, dst_w, dst_h);
    if (cairo_surface_status(out) == CAIRO_STATUS_SUCCESS) {
        uint8_t *dst_buf = cairo_image_surface_get_data(out);
        int dst_stride = cairo_image_surface_get_stride(out);
        for (int y = 0; y < dst_h; y++) {
            uint32_t *row = (uint32_t *)(dst_buf + (size_t)y * (size_t)dst_stride);
            for (int x = 0; x < dst_w; x++) {
                uint32_t px = (uint32_t)XGetPixel(img, x, y);
                /* Ensure opaque alpha channel when compositing 24-bit windows */
                if ((px & 0xFF000000U) == 0 && (px & 0x00FFFFFFU) != 0) {
                    px |= 0xFF000000U;
                } else {
                    px |= 0xFF000000U;
                }
                row[x] = px;
            }
        }
        cairo_surface_mark_dirty(out);
    } else {
        cairo_surface_destroy(out);
        out = NULL;
    }
    XDestroyImage(img);
    return out;
}

void mutara_snapshot_cache_store(
    MutaraSnapshotCache *cache,
    Window xid,
    cairo_surface_t *surf
) {
    if (!cache || xid == None || !surf) {
        return;
    }
    int target_idx = -1;
    uint64_t oldest_stamp = UINT64_MAX;
    for (int i = 0; i < MUTARA_SNAPSHOT_CACHE_SLOTS; i++) {
        if (cache->slots[i].xid == xid) {
            target_idx = i;
            break;
        }
        if (cache->slots[i].xid == None && target_idx < 0) {
            target_idx = i;
            break;
        }
        if (cache->slots[i].stamp < oldest_stamp) {
            oldest_stamp = cache->slots[i].stamp;
            target_idx = i;
        }
    }
    if (target_idx < 0) {
        target_idx = 0;
    }
    if (cache->slots[target_idx].surface) {
        cairo_surface_destroy(cache->slots[target_idx].surface);
    }
    cache->slots[target_idx].xid = xid;
    cache->slots[target_idx].stamp = ++cache->next_stamp;
    cache->slots[target_idx].surface = cairo_surface_reference(surf);
}

cairo_surface_t *mutara_snapshot_cache_lookup(const MutaraSnapshotCache *cache, Window xid) {
    if (!cache || xid == None) {
        return NULL;
    }
    for (int i = 0; i < MUTARA_SNAPSHOT_CACHE_SLOTS; i++) {
        if (cache->slots[i].xid == xid && cache->slots[i].surface) {
            return cache->slots[i].surface;
        }
    }
    return NULL;
}

void mutara_snapshot_cache_prune(
    MutaraSnapshotCache *cache,
    const MutaraWindowItem *live_items,
    int live_count
) {
    if (!cache) {
        return;
    }
    for (int i = 0; i < MUTARA_SNAPSHOT_CACHE_SLOTS; i++) {
        if (cache->slots[i].xid == None) {
            continue;
        }
        bool still_open = false;
        for (int j = 0; j < live_count; j++) {
            if (live_items[j].xid == cache->slots[i].xid) {
                still_open = true;
                break;
            }
        }
        if (!still_open) {
            if (cache->slots[i].surface) {
                cairo_surface_destroy(cache->slots[i].surface);
            }
            memset(&cache->slots[i], 0, sizeof(cache->slots[i]));
        }
    }
}

void mutara_snapshot_cache_clear(MutaraSnapshotCache *cache) {
    if (!cache) {
        return;
    }
    for (int i = 0; i < MUTARA_SNAPSHOT_CACHE_SLOTS; i++) {
        if (cache->slots[i].surface) {
            cairo_surface_destroy(cache->slots[i].surface);
        }
    }
    memset(cache, 0, sizeof(*cache));
}

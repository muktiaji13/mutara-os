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
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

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

cairo_surface_t *mutara_x11_load_single_window_icon(
    Display *dpy,
    Window win,
    const char *wm_class,
    int target_size
) {
    if (!dpy || win == None || target_size <= 0) {
        return NULL;
    }
    MutaraX11ErrFn prev = push_x11_trap(dpy);
    cairo_surface_t *icon = load_net_wm_icon_surface(dpy, win, target_size);
    pop_x11_trap(dpy, prev);
    if (!icon) {
        icon = load_gtk_theme_icon_surface(wm_class, target_size);
    }
    return icon;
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
        uint32_t win_ws = 0;
        if (!get_cardinal_prop(dpy, w, a_desk, &win_ws)) {
            continue;
        }

        XWindowAttributes attr;
        memset(&attr, 0, sizeof(attr));
        g_x11_error_caught = 0;
        if (!XGetWindowAttributes(dpy, w, &attr) || g_x11_error_caught ||
            attr.width <= 0 || attr.height <= 0) {
            g_x11_error_caught = 0;
            continue;
        }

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

        Window child = None;
        int tx = attr.x, ty = attr.y;
        XTranslateCoordinates(dpy, w, root, 0, 0, &tx, &ty, &child);
        item.x = tx;
        item.y = ty;
        item.w = attr.width;
        item.h = attr.height;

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

static Window resolve_toplevel_frame_window(Display *dpy, Window client_xid) {
    Window cur = client_xid;
    for (int hop = 0; hop < 8; hop++) {
        Window root = None;
        Window parent = None;
        Window *children = NULL;
        unsigned int nchild = 0;
        if (!XQueryTree(dpy, cur, &root, &parent, &children, &nchild)) {
            break;
        }
        if (children) {
            XFree(children);
        }
        if (parent == root || parent == None) {
            return cur;
        }
        cur = parent;
    }
    return client_xid;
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
    Window target_xid = resolve_toplevel_frame_window(dpy, xid);
    XWindowAttributes attr;
    memset(&attr, 0, sizeof(attr));
    Pixmap src_pix = None;
    Drawable src_draw = None;

    for (int attempt = 0; attempt < 2; attempt++) {
        Window cand = (attempt == 0) ? target_xid : xid;
        if (attempt == 1 && cand == target_xid) {
            break;
        }
        g_x11_error_caught = 0;
        memset(&attr, 0, sizeof(attr));
        if (!XGetWindowAttributes(dpy, cand, &attr) || attr.map_state != IsViewable ||
            attr.width <= 0 || attr.height <= 0 || g_x11_error_caught) {
            continue;
        }
        src_pix = XCompositeNameWindowPixmap(dpy, cand);
        XSync(dpy, False);
        if (!g_x11_error_caught && src_pix != None) {
            src_draw = (Drawable)src_pix;
            break;
        }
        if (src_pix != None) {
            XFreePixmap(dpy, src_pix);
            src_pix = None;
        }
    }

    /* Fallback when no XComposite manager redirected root subwindows (e.g. uncomposited Xvfb):
     * read directly from the viewable window drawable with IncludeInferiors instead of an
     * unpainted freshly-redirected backing pixmap. */
    if (src_draw == None) {
        Window cand = (xid != None) ? xid : target_xid;
        g_x11_error_caught = 0;
        memset(&attr, 0, sizeof(attr));
        if (XGetWindowAttributes(dpy, cand, &attr) && attr.map_state == IsViewable &&
            attr.width > 0 && attr.height > 0 && !g_x11_error_caught) {
            src_draw = (Drawable)cand;
        } else if (target_xid != cand) {
            g_x11_error_caught = 0;
            memset(&attr, 0, sizeof(attr));
            if (XGetWindowAttributes(dpy, target_xid, &attr) && attr.map_state == IsViewable &&
                attr.width > 0 && attr.height > 0 && !g_x11_error_caught) {
                src_draw = (Drawable)target_xid;
            }
        }
    }

    if (src_draw == None) {
        pop_x11_trap(dpy, prev);
        return NULL;
    }

    XRenderPictFormat *src_fmt = XRenderFindVisualFormat(dpy, attr.visual);
    XRenderPictFormat *dst_fmt = XRenderFindStandardFormat(dpy, PictStandardARGB32);
    if (!src_fmt || !dst_fmt) {
        if (src_pix != None) {
            XFreePixmap(dpy, src_pix);
        }
        pop_x11_trap(dpy, prev);
        return NULL;
    }

    double scale_w = (double)attr.width / (double)dst_w;
    double scale_h = (double)attr.height / (double)dst_h;
    double fit_scale = scale_w > scale_h ? scale_w : scale_h;
    if (fit_scale <= 0.0) {
        fit_scale = 1.0;
    }
    int fit_w = (int)lround((double)attr.width / fit_scale);
    int fit_h = (int)lround((double)attr.height / fit_scale);
    if (fit_w < 1) {
        fit_w = 1;
    } else if (fit_w > dst_w) {
        fit_w = dst_w;
    }
    if (fit_h < 1) {
        fit_h = 1;
    } else if (fit_h > dst_h) {
        fit_h = dst_h;
    }

    XRenderPictureAttributes pa;
    memset(&pa, 0, sizeof(pa));
    unsigned long src_pa_mask = 0;
    if (src_pix == None) {
        pa.subwindow_mode = IncludeInferiors;
        src_pa_mask = CPSubwindowMode;
    }
    Picture src_pic = XRenderCreatePicture(dpy, src_draw, src_fmt, src_pa_mask, &pa);
    Pixmap dst_pix = XCreatePixmap(
        dpy, DefaultRootWindow(dpy), (unsigned)fit_w, (unsigned)fit_h, 32
    );
    XRenderPictureAttributes dst_pa;
    memset(&dst_pa, 0, sizeof(dst_pa));
    Picture dst_pic = (dst_pix != None)
        ? XRenderCreatePicture(dpy, dst_pix, dst_fmt, 0, &dst_pa)
        : None;
    if (src_pic == None || dst_pix == None || dst_pic == None || g_x11_error_caught) {
        if (dst_pic != None) {
            XRenderFreePicture(dpy, dst_pic);
        }
        if (dst_pix != None) {
            XFreePixmap(dpy, dst_pix);
        }
        if (src_pic != None) {
            XRenderFreePicture(dpy, src_pic);
        }
        if (src_pix != None) {
            XFreePixmap(dpy, src_pix);
        }
        pop_x11_trap(dpy, prev);
        return NULL;
    }

    XRenderColor slate_fill = { 0x0F0FU, 0x1717U, 0x2A2AU, 0xFFFFU };
    XRenderFillRectangle(
        dpy, PictOpSrc, dst_pic, &slate_fill, 0, 0, (unsigned)fit_w, (unsigned)fit_h
    );

    XTransform xf;
    memset(&xf, 0, sizeof(xf));
    xf.matrix[0][0] = XDoubleToFixed((double)attr.width / (double)fit_w);
    xf.matrix[1][1] = XDoubleToFixed((double)attr.height / (double)fit_h);
    xf.matrix[2][2] = XDoubleToFixed(1.0);
    XRenderSetPictureTransform(dpy, src_pic, &xf);
    XRenderSetPictureFilter(dpy, src_pic, FilterBilinear, NULL, 0);
    XRenderComposite(
        dpy, PictOpOver, src_pic, None, dst_pic, 0, 0, 0, 0, 0, 0, (unsigned)fit_w, (unsigned)fit_h
    );

    XImage *img = XGetImage(
        dpy, dst_pix, 0, 0, (unsigned)fit_w, (unsigned)fit_h, AllPlanes, ZPixmap
    );

    XRenderFreePicture(dpy, dst_pic);
    XFreePixmap(dpy, dst_pix);
    XRenderFreePicture(dpy, src_pic);
    if (src_pix != None) {
        XFreePixmap(dpy, src_pix);
    }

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
                row[x] = 0xFF0F172AU;
            }
        }
        int ox = (dst_w - fit_w) / 2;
        int oy = (dst_h - fit_h) / 2;
        for (int y = 0; y < fit_h; y++) {
            uint32_t *row = (uint32_t *)(dst_buf + (size_t)(oy + y) * (size_t)dst_stride);
            for (int x = 0; x < fit_w; x++) {
                uint32_t px = (uint32_t)XGetPixel(img, x, y);
                row[ox + x] = px | 0xFF000000U;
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
    int match_idx = -1;
    int first_free = -1;
    int oldest_idx = 0;
    uint64_t oldest_stamp = UINT64_MAX;
    for (int i = 0; i < MUTARA_SNAPSHOT_CACHE_SLOTS; i++) {
        if (cache->slots[i].xid == xid) {
            match_idx = i;
            break;
        }
        if (cache->slots[i].xid == None && first_free < 0) {
            first_free = i;
        }
        if (cache->slots[i].stamp < oldest_stamp) {
            oldest_stamp = cache->slots[i].stamp;
            oldest_idx = i;
        }
    }
    int target_idx = (match_idx >= 0) ? match_idx : (first_free >= 0 ? first_free : oldest_idx);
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

static int mask_shift_and_bits_x11(unsigned long mask, int *out_bits) {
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

static uint32_t scale_ch_u8(unsigned long px, unsigned long mask, int shift, int bits) {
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

void mutara_add_rounded_rect_path(cairo_t *cr, double x, double y, double w, double h, double r) {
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

static void fill_slate_bg(cairo_surface_t *surf, int w, int h) {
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

cairo_pattern_t *mutara_get_frost_grain_pattern(void) {
    static cairo_pattern_t *cached_grain = NULL;
    if (cached_grain) {
        return cached_grain;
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
            uint32_t a = (rng >> 28) % 10U;
            pix[y * stride + x] = (a << 24) | (a << 16) | (a << 8) | a;
        }
    }
    cairo_surface_mark_dirty(surf);
    cached_grain = cairo_pattern_create_for_surface(surf);
    cairo_pattern_set_extend(cached_grain, CAIRO_EXTEND_REPEAT);
    cairo_surface_destroy(surf);
    return cached_grain;
}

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
) {
    cairo_save(cr);
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string(font_desc_str);
    pango_layout_set_font_description(layout, desc);
    pango_layout_set_text(layout, text ? text : "", -1);
    pango_layout_set_alignment(layout, align);
    if (max_w > 0.0) {
        pango_layout_set_width(layout, (int)(max_w * PANGO_SCALE));
        if (single_line_ellipsize) {
            pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
            pango_layout_set_single_paragraph_mode(layout, TRUE);
        }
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

void mutara_get_active_monitor_geometry(GdkRectangle *out_geom) {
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

void mutara_capture_frosted_backdrop(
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
    fill_slate_bg(raw, w, h);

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
                    int r_shift = mask_shift_and_bits_x11(ximg->red_mask, &r_bits);
                    int g_shift = mask_shift_and_bits_x11(ximg->green_mask, &g_bits);
                    int b_shift = mask_shift_and_bits_x11(ximg->blue_mask, &b_bits);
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
                            uint32_t r = scale_ch_u8(px, ximg->red_mask, r_shift, r_bits);
                            uint32_t g = scale_ch_u8(px, ximg->green_mask, g_shift, g_bits);
                            uint32_t b = scale_ch_u8(px, ximg->blue_mask, b_shift, b_bits);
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

    /* OS-02: Downsample 2x before 2-pass box blur + frosted enhance (4x fewer CPU pixels) */
    int hw = (w + 1) / 2;
    int hh = (h + 1) / 2;
    if (hw < 1) {
        hw = 1;
    }
    if (hh < 1) {
        hh = 1;
    }
    cairo_surface_t *half_src = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, hw, hh);
    cairo_surface_t *half_dst = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, hw, hh);
    {
        cairo_t *hcr = cairo_create(half_src);
        cairo_scale(hcr, (double)hw / (double)w, (double)hh / (double)h);
        cairo_set_source_surface(hcr, raw, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(hcr), CAIRO_FILTER_BILINEAR);
        cairo_paint(hcr);
        cairo_destroy(hcr);
    }

    size_t px_count = (size_t)hw * (size_t)hh;
    uint32_t *tmp = (uint32_t *)malloc(px_count * sizeof(uint32_t));
    cairo_surface_flush(half_src);
    cairo_surface_flush(half_dst);
    if (tmp &&
        cairo_image_surface_get_stride(half_src) == hw * 4 &&
        cairo_image_surface_get_stride(half_dst) == hw * 4) {
        mutara_box_blur_argb32(
            (const uint32_t *)cairo_image_surface_get_data(half_src),
            (uint32_t *)cairo_image_surface_get_data(half_dst),
            tmp,
            hw,
            hh,
            MUTARA_BLUR_RADIUS,
            MUTARA_BLUR_PASSES
        );
        mutara_frosted_glass_enhance_argb32(
            (uint32_t *)cairo_image_surface_get_data(half_dst), hw, hh
        );
        cairo_surface_mark_dirty(half_dst);

        cairo_t *bcr = cairo_create(blur);
        cairo_scale(bcr, (double)w / (double)hw, (double)h / (double)hh);
        cairo_set_source_surface(bcr, half_dst, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(bcr), CAIRO_FILTER_BILINEAR);
        cairo_paint(bcr);
        cairo_destroy(bcr);
    } else {
        fill_slate_bg(blur, w, h);
    }
    free(tmp);
    cairo_surface_destroy(half_src);
    cairo_surface_destroy(half_dst);

    *out_raw = raw;
    *out_blur = blur;
}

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
) {
    GdkScreen *screen = widget ? gtk_widget_get_screen(widget) : NULL;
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

    if (style == MUTARA_STYLE_SOLID) {
        if (composited || raw_bg) {
            cairo_save(cr);
            for (int i = 0; i < 3; i++) {
                double expand = 3.2 - (double)i * 1.0;
                double oy = 1.6 - (double)i * 0.4;
                mutara_add_rounded_rect_path(
                    cr,
                    pad - expand,
                    pad - expand + oy,
                    (double)card_w + expand * 2.0,
                    (double)card_h + expand * 2.0,
                    radius + expand
                );
                cairo_set_source_rgba(cr, 2.0 / 255.0, 6.0 / 255.0, 16.0 / 255.0, 0.06);
                cairo_fill(cr);
            }
            cairo_restore(cr);
        }

        mutara_add_rounded_rect_path(cr, cx, cy, cw, ch, radius);
        cairo_set_source_rgb(cr, 17.0 / 255.0, 24.0 / 255.0, 39.0 / 255.0);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgb(cr, 51.0 / 255.0, 65.0 / 255.0, 85.0 / 255.0);
        cairo_stroke(cr);
        return;
    }

    /* Frosted Acrylic Glass path */
    cairo_save(cr);
    for (int i = 0; i < 4; i++) {
        double expand = 4.5 - (double)i * 1.1;
        double oy = 2.2 - (double)i * 0.4;
        mutara_add_rounded_rect_path(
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

    cairo_save(cr);
    mutara_add_rounded_rect_path(cr, cx, cy, cw, ch, radius);
    cairo_clip(cr);

    if (blur_bg) {
        cairo_set_source_surface(cr, blur_bg, 0.0, 0.0);
        cairo_paint_with_alpha(cr, composited ? 0.92 : 1.0);
    }

    cairo_pattern_t *tint = cairo_pattern_create_linear(0.0, pad, 0.0, pad + (double)card_h);
    cairo_pattern_add_color_stop_rgba(tint, 0.0, 18.0 / 255.0, 28.0 / 255.0, 48.0 / 255.0, 0.24);
    cairo_pattern_add_color_stop_rgba(tint, 1.0, 11.0 / 255.0, 17.0 / 255.0, 30.0 / 255.0, 0.36);
    cairo_set_source(cr, tint);
    cairo_paint(cr);
    cairo_pattern_destroy(tint);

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

    cairo_pattern_t *grain = mutara_get_frost_grain_pattern();
    if (grain) {
        cairo_set_source(cr, grain);
        cairo_paint(cr);
    }
    cairo_restore(cr);

    cairo_pattern_t *rim = cairo_pattern_create_linear(
        pad, pad, pad + (double)card_w, pad + (double)card_h
    );
    cairo_pattern_add_color_stop_rgba(rim, 0.0, 1.0, 1.0, 1.0, 0.42);
    cairo_pattern_add_color_stop_rgba(rim, 0.45, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.25);
    cairo_pattern_add_color_stop_rgba(rim, 1.0, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.18);
    mutara_add_rounded_rect_path(cr, cx, cy, cw, ch, radius);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source(cr, rim);
    cairo_stroke(cr);
    cairo_pattern_destroy(rim);

    cairo_pattern_t *inner_rim = cairo_pattern_create_linear(pad, pad, pad, pad + (double)card_h * 0.55);
    cairo_pattern_add_color_stop_rgba(inner_rim, 0.0, 1.0, 1.0, 1.0, 0.12);
    cairo_pattern_add_color_stop_rgba(inner_rim, 1.0, 1.0, 1.0, 1.0, 0.0);
    mutara_add_rounded_rect_path(cr, cx + 1.0, cy + 1.0, cw - 2.0, ch - 2.0, radius - 1.0);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source(cr, inner_rim);
    cairo_stroke(cr);
    cairo_pattern_destroy(inner_rim);
}

void mutara_apply_rounded_window_shape(GtkWidget *win, int card_w, int card_h, double radius) {
    GdkWindow *gwin = win ? gtk_widget_get_window(win) : NULL;
    if (!gwin) {
        return;
    }
    GdkScreen *screen = gtk_widget_get_screen(win);
    bool composited = screen && gdk_screen_is_composited(screen) &&
                      gdk_screen_get_rgba_visual(screen) != NULL;
    if (composited) {
        gdk_window_shape_combine_region(gwin, NULL, 0, 0);
        return;
    }
    int total_w = card_w + MUTARA_GLASS_PAD * 2;
    int total_h = card_h + MUTARA_GLASS_PAD * 2;
    cairo_surface_t *mask = cairo_image_surface_create(CAIRO_FORMAT_A1, total_w, total_h);
    if (cairo_surface_status(mask) == CAIRO_STATUS_SUCCESS) {
        cairo_t *cr = cairo_create(mask);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
        mutara_add_rounded_rect_path(
            cr, (double)MUTARA_GLASS_PAD, (double)MUTARA_GLASS_PAD, (double)card_w, (double)card_h, radius
        );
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


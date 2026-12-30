/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "osd_core.h"
#include "config_ui.h"
#include "gesture.h"
#include "x11_windows.h"
#include "workspace_overview.h"
#include "switcher.h"
#include "wifi_core.h"
#include "wifi_popup.h"
#include "launchpad.h"
#include "dock.h"

#include <cairo.h>
#include <errno.h>
#include <fcntl.h>
#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <gio/gio.h>
#include <gio/gunixfdlist.h>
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

#define OSD_WIN_W (MUTARA_OSD_WIDTH + MUTARA_GLASS_PAD * 2)
#define OSD_WIN_H (MUTARA_OSD_HEIGHT + MUTARA_GLASS_PAD * 2)
#define POPUP_WIN_W (MUTARA_POPUP_WIDTH + MUTARA_GLASS_PAD * 2)
#define POPUP_WIN_H (MUTARA_POPUP_HEIGHT + MUTARA_GLASS_PAD * 2)

#define WS_PILL_W 220
#define WS_PILL_H 48
#define WS_PILL_RADIUS 14.0
#define WS_PILL_HIDE_MS 750
#define WS_PILL_WIN_W (WS_PILL_W + MUTARA_GLASS_PAD * 2)
#define WS_PILL_WIN_H (WS_PILL_H + MUTARA_GLASS_PAD * 2)

#define MUTARA_IPC_CMD_OVERVIEW 1L
#define MUTARA_IPC_CMD_RELOAD_CFG 2L
#define MUTARA_IPC_CMD_LAUNCHPAD 3L
#define MUTARA_IPC_CMD_APP_MENU 4L
#define MUTARA_IPC_CMD_LOCK_SCREEN 5L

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

    /* Desktop appearance & multitasking config + inotify watcher */
    MutaraDesktopUiConfig raw_ui;
    MutaraEffectiveDesktopUi eff_ui;
    int cfg_inotify_fd;
    int cfg_inotify_wd;
    guint cfg_io_source;

    /* Bottom-center compact OSD pill */
    GtkWidget *osd_win;
    cairo_surface_t *osd_raw_bg;
    cairo_surface_t *osd_blur_bg;
    OsdKind osd_kind;
    int osd_pct;
    bool osd_muted;
    bool osd_hovered;
    bool osd_dragging;
    guint osd_hide_timer;

    /* Bottom-center 750 ms mini workspace indicator pill */
    GtkWidget *ws_pill_win;
    cairo_surface_t *ws_raw_bg;
    cairo_surface_t *ws_blur_bg;
    guint ws_pill_hide_timer;
    int ws_pill_current;
    int ws_pill_count;
    char ws_pill_name[64];

    /* Top-bar brightness status tray icon + quick-slider popup */
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GtkStatusIcon *tray_icon;
    G_GNUC_END_IGNORE_DEPRECATIONS
    GtkWidget *popup_win;
    cairo_surface_t *popup_raw_bg;
    cairo_surface_t *popup_blur_bg;
    int popup_pct;
    bool popup_dragging;

    /* XInput2 chord-safe Super_L tap detector, 2.4 touchpad swipe grab + XF86Audio key watcher */
    Display *xi_dpy;
    int xi_opcode;
    bool xi_swipe_supported;
    bool xi_swipe_grabbed;
    MutaraSwipeTracker xi_swipe_tracker;
    KeyCode super_l_kc;
    KeyCode audio_up_kc;
    KeyCode audio_down_kc;
    KeyCode audio_mute_kc;
    KeyCode tab_kc;
    MutaraSuperTapState super_tap;

    /* EWMH workspace tracker + global Alt+Tab / Alt+Shift+Tab / Super+Tab grabs */
    Display *wm_dpy;
    guint wm_io_source;
    Atom atom_cur_desktop;
    Atom atom_client_list;
    Atom atom_client_stack;
    Atom atom_active_win;
    Atom atom_showing_desk;
    MutaraWorkspaceHistory ws_hist;
    int64_t last_swipe_fire_us;

    /* Single-instance lock & IPC channel */
    Display *lock_dpy;
    Window lock_win;
    Atom atom_ipc_cmd;
    guint ipc_io_source;

    /* Direct libinput 3-finger touchpad gesture watcher & multitasking overlays */
    MutaraGestureWatcher *gesture_watcher;
    MutaraWorkspaceOverview *overview;
    MutaraSwitcher *switcher;
    MutaraWifiPopup *wifi_popup;
    MutaraLaunchpad *launchpad;
    MutaraDock *dock;
    guint dock_wm_debounce_id;

    /* OS-03: systemd-logind PrepareForSleep subscriber, delay inhibitor & pre-suspend X11 lock shield */
    GDBusConnection *sys_bus;
    guint logind_sleep_sub_id;
    guint logind_unlock_sub_id;
    int sleep_inhibit_fd;
    GtkWidget *lock_shield_win;
    bool lock_shield_active;

    /* Preview helper flags */
    bool preview_mode;
} MutaraOsdApp;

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
    mutara_add_rounded_rect_path(cr, tx, ty, tw, th, r);
    cairo_set_source_rgba(cr, 30.0 / 255.0, 41.0 / 255.0, 59.0 / 255.0, 0.92);
    cairo_fill(cr);

    double fill_w = tw * ratio;
    if (fill_w >= 4.0) {
        cairo_save(cr);
        mutara_add_rounded_rect_path(cr, tx, ty, fill_w, th, r);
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

    if (app->ws_pill_win && gtk_widget_get_visible(app->ws_pill_win)) {
        gtk_widget_hide(app->ws_pill_win);
    }

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    int x = 0, y = 0;
    mutara_compute_osd_position(mon.x, mon.y, mon.width, mon.height, &x, &y);

    bool already_visible = gtk_widget_get_visible(app->osd_win);
    int win_x = x - MUTARA_GLASS_PAD;
    int win_y = y - MUTARA_GLASS_PAD;
    if (!already_visible) {
        if (app->eff_ui.style == MUTARA_STYLE_GLASS) {
            mutara_capture_frosted_backdrop(
                gdk_display_get_default(),
                win_x,
                win_y,
                OSD_WIN_W,
                OSD_WIN_H,
                &app->osd_raw_bg,
                &app->osd_blur_bg
            );
        } else {
            if (app->osd_raw_bg) {
                cairo_surface_destroy(app->osd_raw_bg);
                app->osd_raw_bg = NULL;
            }
            if (app->osd_blur_bg) {
                cairo_surface_destroy(app->osd_blur_bg);
                app->osd_blur_bg = NULL;
            }
        }
        gtk_window_move(GTK_WINDOW(app->osd_win), win_x, win_y);
        gtk_widget_show_all(app->osd_win);
        mutara_apply_rounded_window_shape(
            app->osd_win, MUTARA_OSD_WIDTH, MUTARA_OSD_HEIGHT, MUTARA_OSD_RADIUS
        );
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
    mutara_paint_surface_card(
        widget,
        cr,
        app->eff_ui.style,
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
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 10",
        lbl,
        198.0,
        24.0,
        42.0,
        PANGO_ALIGN_RIGHT,
        false,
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
    mutara_paint_surface_card(
        widget,
        cr,
        app->eff_ui.style,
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

    mutara_draw_pango_text(
        cr,
        "Inter Medium 9",
        "Display Brightness",
        16.0,
        18.0,
        170.0,
        PANGO_ALIGN_LEFT,
        false,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );

    char pct_buf[16];
    snprintf(pct_buf, sizeof(pct_buf), "%d%%", app->popup_pct);
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 10",
        pct_buf,
        206.0,
        18.0,
        42.0,
        PANGO_ALIGN_RIGHT,
        false,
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
    if (app->wifi_popup) {
        mutara_wifi_popup_hide(app->wifi_popup);
    }
    if (toggle_if_visible && gtk_widget_get_visible(app->popup_win)) {
        gtk_widget_hide(app->popup_win);
        return;
    }

    int cur_pct = app->popup_pct;
    (void)mutara_read_backlight(app->backlight_dir, NULL, NULL, &cur_pct);
    app->popup_pct = cur_pct;

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);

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
    if (app->eff_ui.style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(),
            win_px,
            win_py,
            POPUP_WIN_W,
            POPUP_WIN_H,
            &app->popup_raw_bg,
            &app->popup_blur_bg
        );
    } else {
        if (app->popup_raw_bg) {
            cairo_surface_destroy(app->popup_raw_bg);
            app->popup_raw_bg = NULL;
        }
        if (app->popup_blur_bg) {
            cairo_surface_destroy(app->popup_blur_bg);
            app->popup_blur_bg = NULL;
        }
    }
    gtk_window_move(GTK_WINDOW(app->popup_win), win_px, win_py);
    gtk_widget_show_all(app->popup_win);
    mutara_apply_rounded_window_shape(
        app->popup_win, MUTARA_POPUP_WIDTH, MUTARA_POPUP_HEIGHT, MUTARA_POPUP_RADIUS
    );
    if (gtk_widget_get_window(app->popup_win)) {
        gdk_window_move(gtk_widget_get_window(app->popup_win), win_px, win_py);
    }
    gtk_window_present(GTK_WINDOW(app->popup_win));
}

static gboolean on_ws_pill_hide_timeout(gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->ws_pill_hide_timer = 0;
    if (app->ws_pill_win && gtk_widget_get_visible(app->ws_pill_win)) {
        gtk_widget_hide(app->ws_pill_win);
    }
    return G_SOURCE_REMOVE;
}

static void show_workspace_pill(
    MutaraOsdApp *app,
    int ws_index,
    int ws_count,
    const char *ws_name
) {
    if (!app || !app->ws_pill_win) {
        return;
    }
    if (ws_count < 1) {
        ws_count = 4;
    }
    if (ws_index < 0) {
        ws_index = 0;
    }
    app->ws_pill_current = ws_index;
    app->ws_pill_count = ws_count > MUTARA_MAX_WORKSPACES ? MUTARA_MAX_WORKSPACES : ws_count;
    if (ws_name && ws_name[0] != '\0') {
        snprintf(app->ws_pill_name, sizeof(app->ws_pill_name), "%s", ws_name);
    } else {
        snprintf(app->ws_pill_name, sizeof(app->ws_pill_name), "Workspace %d", ws_index + 1);
    }

    if (app->osd_win && gtk_widget_get_visible(app->osd_win)) {
        gtk_widget_hide(app->osd_win);
    }

    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    int x = 0, y = 0;
    mutara_compute_osd_position(mon.x, mon.y, mon.width, mon.height, &x, &y);
    x += (MUTARA_OSD_WIDTH - WS_PILL_W) / 2;

    bool already_visible = gtk_widget_get_visible(app->ws_pill_win);
    int win_x = x - MUTARA_GLASS_PAD;
    int win_y = y - MUTARA_GLASS_PAD;
    if (!already_visible) {
        if (app->eff_ui.style == MUTARA_STYLE_GLASS) {
            mutara_capture_frosted_backdrop(
                gdk_display_get_default(),
                win_x,
                win_y,
                WS_PILL_WIN_W,
                WS_PILL_WIN_H,
                &app->ws_raw_bg,
                &app->ws_blur_bg
            );
        } else {
            if (app->ws_raw_bg) {
                cairo_surface_destroy(app->ws_raw_bg);
                app->ws_raw_bg = NULL;
            }
            if (app->ws_blur_bg) {
                cairo_surface_destroy(app->ws_blur_bg);
                app->ws_blur_bg = NULL;
            }
        }
        gtk_window_move(GTK_WINDOW(app->ws_pill_win), win_x, win_y);
        gtk_widget_show_all(app->ws_pill_win);
        mutara_apply_rounded_window_shape(app->ws_pill_win, WS_PILL_W, WS_PILL_H, WS_PILL_RADIUS);
        if (gtk_widget_get_window(app->ws_pill_win)) {
            gdk_window_move(gtk_widget_get_window(app->ws_pill_win), win_x, win_y);
            gdk_window_raise(gtk_widget_get_window(app->ws_pill_win));
        }
    } else {
        gtk_window_move(GTK_WINDOW(app->ws_pill_win), win_x, win_y);
        gtk_widget_queue_draw(app->ws_pill_win);
    }

    if (app->ws_pill_hide_timer != 0) {
        g_source_remove(app->ws_pill_hide_timer);
        app->ws_pill_hide_timer = 0;
    }
    if (!app->preview_mode) {
        app->ws_pill_hide_timer = g_timeout_add(WS_PILL_HIDE_MS, on_ws_pill_hide_timeout, app);
    }
}

static gboolean on_draw_ws_pill(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    int dots = app->ws_pill_count < 1 ? 4 : (app->ws_pill_count > 6 ? 6 : app->ws_pill_count);
    double ratio = (double)(app->ws_pill_current + 1) / (double)dots;
    mutara_paint_surface_card(
        widget,
        cr,
        app->eff_ui.style,
        WS_PILL_W,
        WS_PILL_H,
        WS_PILL_RADIUS,
        app->ws_raw_bg,
        app->ws_blur_bg,
        ratio,
        true
    );

    cairo_save(cr);
    cairo_translate(cr, (double)MUTARA_GLASS_PAD, (double)MUTARA_GLASS_PAD);

    double dots_w = (double)dots * 10.0 + (double)(dots - 1) * 5.0;
    double label_max_w = (double)WS_PILL_W - dots_w - 34.0;
    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 10",
        app->ws_pill_name[0] ? app->ws_pill_name : "Workspace 1",
        16.0,
        (double)WS_PILL_H * 0.5,
        label_max_w,
        PANGO_ALIGN_LEFT,
        true,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );

    double dot_x0 = (double)WS_PILL_W - 16.0 - dots_w;
    double dot_y = (double)WS_PILL_H * 0.5;
    for (int i = 0; i < dots; i++) {
        double dx = dot_x0 + (double)i * 15.0 + 5.0;
        if (i == app->ws_pill_current) {
            cairo_set_source_rgba(cr, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0, 0.35);
            cairo_arc(cr, dx, dot_y, 5.8, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
            cairo_set_source_rgb(cr, 6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
            cairo_arc(cr, dx, dot_y, 3.8, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        } else {
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.38);
            cairo_arc(cr, dx, dot_y, 3.2, 0.0, 2.0 * M_PI);
            cairo_fill(cr);
        }
    }

    cairo_restore(cr);
    return TRUE;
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

static void on_gesture_action(MutaraSwipeAction action, void *user_data);

static bool g_xi_grab_error = false;
static int on_xi_x11_error(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    g_xi_grab_error = true;
    return 0;
}

static void sync_xi_swipe_grab(MutaraOsdApp *app, bool enable) {
    if (!app || !app->xi_dpy || !app->xi_swipe_supported) {
        return;
    }
    int (*prev_err)(Display *, XErrorEvent *) = XSetErrorHandler(on_xi_x11_error);
    g_xi_grab_error = false;

    if (enable && !app->xi_swipe_grabbed) {
        unsigned char gmask_bits[XIMaskLen(XI_LASTEVENT)];
        memset(gmask_bits, 0, sizeof(gmask_bits));
        XISetMask(gmask_bits, XI_GestureSwipeBegin);
        XISetMask(gmask_bits, XI_GestureSwipeUpdate);
        XISetMask(gmask_bits, XI_GestureSwipeEnd);

        XIEventMask gmask;
        gmask.deviceid = XIAllMasterDevices;
        gmask.mask_len = (int)sizeof(gmask_bits);
        gmask.mask = gmask_bits;

        XIGrabModifiers mod;
        mod.modifiers = (int)XIAnyModifier;
        mod.status = 0;

        int rc = XIGrabSwipeGestureBegin(
            app->xi_dpy,
            XIAllMasterDevices,
            DefaultRootWindow(app->xi_dpy),
            GrabModeAsync,
            GrabModeAsync,
            False,
            &gmask,
            1,
            &mod
        );
        XSync(app->xi_dpy, False);
        if (!g_xi_grab_error && rc == 0 && mod.status == XIGrabSuccess) {
            app->xi_swipe_grabbed = true;
            mutara_swipe_end(&app->xi_swipe_tracker, true);
        } else {
            app->xi_swipe_supported = false;
            app->xi_swipe_grabbed = false;
        }
    } else if (!enable && app->xi_swipe_grabbed) {
        XIGrabModifiers mod;
        mod.modifiers = (int)XIAnyModifier;
        mod.status = 0;
        XIUngrabSwipeGestureBegin(
            app->xi_dpy, XIAllMasterDevices, DefaultRootWindow(app->xi_dpy), 1, &mod
        );
        XSync(app->xi_dpy, False);
        app->xi_swipe_grabbed = false;
        mutara_swipe_end(&app->xi_swipe_tracker, true);
    }

    XSetErrorHandler(prev_err);
}

static bool on_dock_is_obscured_cb(void *user_data) {
    const MutaraOsdApp *app = (const MutaraOsdApp *)user_data;
    if (!app) {
        return false;
    }
    return app->lock_shield_active || mutara_launchpad_is_open(app->launchpad) ||
           mutara_overview_is_open(app->overview);
}

static void dismiss_lock_shield(MutaraOsdApp *app) {
    if (!app || !app->lock_shield_active) {
        return;
    }
    app->lock_shield_active = false;
    if (app->lock_shield_win) {
        GdkDisplay *disp = gtk_widget_get_display(app->lock_shield_win);
        GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
        if (seat) {
            gdk_seat_ungrab(seat);
        }
        gtk_widget_hide(app->lock_shield_win);
    }
    if (app->dock) {
        Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
        mutara_dock_notify_wm_event(app->dock, dpy);
    }
}

static gboolean on_lock_shield_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    (void)user_data;
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    cairo_set_source_rgb(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0);
    cairo_paint(cr);

    double cw = 360.0;
    double ch = 96.0;
    double cx = ((double)w - cw) * 0.5;
    double cy = ((double)h - ch) * 0.5;
    mutara_add_rounded_rect_path(cr, cx, cy, cw, ch, 14.0);
    cairo_set_source_rgba(cr, 24.0 / 255.0, 34.0 / 255.0, 53.0 / 255.0, 0.96);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.2);
    cairo_set_source_rgba(cr, 59.0 / 255.0, 130.0 / 255.0, 246.0 / 255.0, 0.68);
    cairo_stroke(cr);

    mutara_draw_pango_text(
        cr,
        "Inter SemiBold 13",
        "MutaraOS Session Shield",
        cx + 18.0,
        cy + 34.0,
        cw - 36.0,
        PANGO_ALIGN_CENTER,
        true,
        241.0 / 255.0,
        245.0 / 255.0,
        249.0 / 255.0
    );
    mutara_draw_pango_text(
        cr,
        "Inter 10",
        "Session locked - authenticate on login screen to resume",
        cx + 18.0,
        cy + 64.0,
        cw - 36.0,
        PANGO_ALIGN_CENTER,
        true,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );
    return TRUE;
}

static gboolean on_lock_shield_key_press(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    (void)w;
    (void)ev;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (mutara_lock_shield_allow_key_dismiss(false)) {
        dismiss_lock_shield(app);
    }
    return TRUE;
}

static void release_sleep_inhibitor(MutaraOsdApp *app) {
    if (app && app->sleep_inhibit_fd >= 0) {
        close(app->sleep_inhibit_fd);
        app->sleep_inhibit_fd = -1;
    }
}

static void on_sleep_inhibit_ready(GObject *src, GAsyncResult *res, gpointer user_data) {
    GDBusConnection *bus = G_DBUS_CONNECTION(src);
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    GUnixFDList *fd_list = NULL;
    GError *err = NULL;
    GVariant *ret = g_dbus_connection_call_with_unix_fd_list_finish(bus, &fd_list, res, &err);
    if (!ret) {
        if (err) {
            g_error_free(err);
        }
        return;
    }
    gint32 fd_idx = -1;
    g_variant_get(ret, "(h)", &fd_idx);
    g_variant_unref(ret);
    if (fd_list && fd_idx >= 0) {
        int fd = g_unix_fd_list_get(fd_list, fd_idx, NULL);
        if (fd >= 0) {
            if (app && app->sys_bus) {
                release_sleep_inhibitor(app);
                app->sleep_inhibit_fd = fd;
            } else {
                close(fd);
            }
        }
    }
    if (fd_list) {
        g_object_unref(fd_list);
    }
}

static void acquire_sleep_inhibitor(MutaraOsdApp *app) {
    if (!app || app->preview_mode || !app->sys_bus || app->sleep_inhibit_fd >= 0) {
        return;
    }
    g_dbus_connection_call_with_unix_fd_list(
        app->sys_bus,
        "org.freedesktop.login1",
        "/org/freedesktop/login1",
        "org.freedesktop.login1.Manager",
        "Inhibit",
        g_variant_new(
            "(ssss)",
            "sleep",
            "MutaraOS OSD",
            "Blank X11 desktop and trigger LightDM lock before suspend",
            "delay"
        ),
        G_VARIANT_TYPE("(h)"),
        G_DBUS_CALL_FLAGS_NONE,
        2000,
        NULL,
        NULL,
        on_sleep_inhibit_ready,
        app
    );
}

static void lock_desktop_session(MutaraOsdApp *app) {
    if (!app || app->preview_mode) {
        return;
    }
    if (mutara_launchpad_is_open(app->launchpad)) {
        mutara_launchpad_close(app->launchpad);
    }
    if (mutara_overview_is_open(app->overview)) {
        mutara_overview_close(app->overview, false);
    }
    if (mutara_switcher_is_open(app->switcher)) {
        mutara_switcher_close(app->switcher, false);
    }
    if (app->wifi_popup) {
        mutara_wifi_popup_hide(app->wifi_popup);
    }
    if (app->popup_win && gtk_widget_get_visible(app->popup_win)) {
        gtk_widget_hide(app->popup_win);
    }

    if (!app->lock_shield_win) {
        GtkWidget *win = gtk_window_new(GTK_WINDOW_POPUP);
        gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
        gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
        gtk_window_set_skip_taskbar_hint(GTK_WINDOW(win), TRUE);
        gtk_window_set_skip_pager_hint(GTK_WINDOW(win), TRUE);
        gtk_widget_set_app_paintable(win, TRUE);
        gtk_widget_set_can_focus(win, TRUE);
        gtk_widget_add_events(win, GDK_KEY_PRESS_MASK | GDK_BUTTON_PRESS_MASK);
        g_signal_connect(win, "draw", G_CALLBACK(on_lock_shield_draw), app);
        g_signal_connect(win, "key-press-event", G_CALLBACK(on_lock_shield_key_press), app);
        app->lock_shield_win = win;
    }

    int shield_x = 0, shield_y = 0, shield_w = 0, shield_h = 0;
    GdkScreen *scr = gtk_widget_get_screen(app->lock_shield_win);
    if (scr) {
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        shield_w = gdk_screen_get_width(scr);
        shield_h = gdk_screen_get_height(scr);
        G_GNUC_END_IGNORE_DEPRECATIONS
    }
    if (shield_w <= 0 || shield_h <= 0) {
        GdkRectangle mon;
        mutara_get_active_monitor_geometry(&mon);
        shield_x = mon.x;
        shield_y = mon.y;
        shield_w = mon.width;
        shield_h = mon.height;
    }
    gtk_widget_set_size_request(app->lock_shield_win, shield_w, shield_h);
    gtk_window_resize(GTK_WINDOW(app->lock_shield_win), shield_w, shield_h);
    gtk_window_move(GTK_WINDOW(app->lock_shield_win), shield_x, shield_y);
    app->lock_shield_active = true;
    gtk_widget_show_all(app->lock_shield_win);
    GdkDisplay *disp = gtk_widget_get_display(app->lock_shield_win);
    GdkWindow *gw = gtk_widget_get_window(app->lock_shield_win);
    if (gw) {
        gdk_window_raise(gw);
        GdkSeat *seat = disp ? gdk_display_get_default_seat(disp) : NULL;
        if (seat) {
            (void)gdk_seat_grab(
                seat, gw, GDK_SEAT_CAPABILITY_KEYBOARD, TRUE, NULL, NULL, NULL, NULL
            );
        }
    }
    if (disp) {
        gdk_display_sync(disp);
    }
    if (app->dock) {
        Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
        mutara_dock_notify_wm_event(app->dock, dpy);
    }

    const char *seat_path = getenv("XDG_SEAT_PATH");
    if (seat_path && seat_path[0] != '\0' && access("/usr/bin/dm-tool", X_OK) == 0) {
        const char *dm_argv[] = {"/usr/bin/dm-tool", "lock", NULL};
        run_detached_cmd(dm_argv);
    } else if (access("/bin/loginctl", X_OK) == 0 || access("/usr/bin/loginctl", X_OK) == 0) {
        const char *lg_argv[] = {"loginctl", "lock-session", NULL};
        run_detached_cmd(lg_argv);
    }
}

static void on_logind_session_unlock(
    GDBusConnection *connection,
    const gchar *sender_name,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *signal_name,
    GVariant *parameters,
    gpointer user_data
) {
    (void)connection;
    (void)sender_name;
    (void)object_path;
    (void)interface_name;
    (void)signal_name;
    (void)parameters;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (app && mutara_lock_shield_allow_key_dismiss(true)) {
        dismiss_lock_shield(app);
    }
}

static void on_logind_prepare_for_sleep(
    GDBusConnection *connection,
    const gchar *sender_name,
    const gchar *object_path,
    const gchar *interface_name,
    const gchar *signal_name,
    GVariant *parameters,
    gpointer user_data
) {
    (void)connection;
    (void)sender_name;
    (void)object_path;
    (void)interface_name;
    (void)signal_name;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (!app || !parameters || !g_variant_is_of_type(parameters, G_VARIANT_TYPE("(b)"))) {
        return;
    }
    gboolean going_to_sleep = FALSE;
    g_variant_get(parameters, "(b)", &going_to_sleep);
    if (mutara_should_lock_on_sleep(going_to_sleep != FALSE, app->preview_mode)) {
        lock_desktop_session(app);
        release_sleep_inhibitor(app);
    } else {
        if (mutara_lock_shield_should_dismiss_on_wake(going_to_sleep != FALSE, app->lock_shield_active)) {
            dismiss_lock_shield(app);
        }
        acquire_sleep_inhibitor(app);
    }
}

static void on_system_bus_ready(GObject *src, GAsyncResult *res, gpointer user_data) {
    (void)src;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    GError *err = NULL;
    GDBusConnection *bus = g_bus_get_finish(res, &err);
    if (!bus) {
        if (err) {
            g_error_free(err);
        }
        return;
    }
    app->sys_bus = bus;
    app->logind_sleep_sub_id = g_dbus_connection_signal_subscribe(
        bus,
        "org.freedesktop.login1",
        "org.freedesktop.login1.Manager",
        "PrepareForSleep",
        "/org/freedesktop/login1",
        NULL,
        G_DBUS_SIGNAL_FLAGS_NONE,
        on_logind_prepare_for_sleep,
        app,
        NULL
    );
    app->logind_unlock_sub_id = g_dbus_connection_signal_subscribe(
        bus,
        "org.freedesktop.login1",
        "org.freedesktop.login1.Session",
        "Unlock",
        NULL,
        NULL,
        G_DBUS_SIGNAL_FLAGS_NONE,
        on_logind_session_unlock,
        app,
        NULL
    );
    acquire_sleep_inhibitor(app);
}

static void start_logind_sleep_watch(MutaraOsdApp *app) {
    if (!app || app->preview_mode) {
        return;
    }
    g_bus_get(G_BUS_TYPE_SYSTEM, NULL, on_system_bus_ready, app);
}

static void toggle_launchpad_overlay(MutaraOsdApp *app) {
    if (!app || !app->launchpad) {
        return;
    }
    if (!mutara_launchpad_is_open(app->launchpad)) {
        if (mutara_overview_is_open(app->overview)) {
            mutara_overview_close(app->overview, false);
        }
        if (mutara_switcher_is_open(app->switcher)) {
            mutara_switcher_close(app->switcher, false);
        }
        if (app->wifi_popup) {
            mutara_wifi_popup_hide(app->wifi_popup);
        }
        if (app->popup_win && gtk_widget_get_visible(app->popup_win)) {
            gtk_widget_hide(app->popup_win);
        }
    }
    mutara_launchpad_toggle(app->launchpad, app->eff_ui.style);
    if (app->dock) {
        Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
        mutara_dock_notify_wm_event(app->dock, dpy);
    }
}

static void on_dock_launchpad_toggle_cb(void *user_data) {
    toggle_launchpad_overlay((MutaraOsdApp *)user_data);
}

static void trigger_primary_app_menu(MutaraOsdApp *app) {
    if (!app) {
        return;
    }
    if (app->eff_ui.desktop_layout == MUTARA_LAYOUT_MACOS_DOCK) {
        toggle_launchpad_overlay(app);
    } else {
        if (mutara_launchpad_is_open(app->launchpad)) {
            mutara_launchpad_close(app->launchpad);
        }
        const char *whisker_argv[] = {"xfce4-popup-whiskermenu", NULL};
        run_detached_cmd(whisker_argv);
    }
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
            int evtype = ev.xcookie.evtype;
            if (evtype == XI_GestureSwipeBegin || evtype == XI_GestureSwipeUpdate ||
                evtype == XI_GestureSwipeEnd) {
                const XIGestureSwipeEvent *gsw = (const XIGestureSwipeEvent *)ev.xcookie.data;
                if (gsw) {
                    bool cancelled = (gsw->flags & XIGestureSwipeEventCancelled) != 0;
                    if (!app->eff_ui.touchpad_gestures || cancelled) {
                        mutara_swipe_end(&app->xi_swipe_tracker, true);
                    } else if (evtype == XI_GestureSwipeBegin) {
                        mutara_swipe_begin(&app->xi_swipe_tracker, gsw->detail);
                    } else if (evtype == XI_GestureSwipeUpdate) {
                        MutaraSwipeAction act = mutara_swipe_update(
                            &app->xi_swipe_tracker,
                            gsw->detail,
                            gsw->delta_unaccel_x,
                            gsw->delta_unaccel_y
                        );
                        if (act != MUTARA_SWIPE_NONE) {
                            on_gesture_action(act, app);
                        }
                    } else {
                        mutara_swipe_end(&app->xi_swipe_tracker, false);
                    }
                }
            } else if (evtype == XI_RawKeyPress || evtype == XI_RawButtonPress ||
                       evtype == XI_RawKeyRelease) {
                const XIRawEvent *raw = (const XIRawEvent *)ev.xcookie.data;
                if (raw) {
                    KeyCode detail_kc = (KeyCode)raw->detail;
                    bool is_super = detail_kc == app->super_l_kc;
                    int64_t now_us = (int64_t)g_get_monotonic_time();
                    if (evtype == XI_RawKeyPress) {
                        bool is_repeat = (raw->flags & XIKeyRepeat) != 0;
                        if ((is_super && is_repeat) ||
                            mutara_launchpad_is_open(app->launchpad) ||
                            mutara_overview_is_open(app->overview) ||
                            mutara_switcher_is_open(app->switcher)) {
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
                        if (!mutara_overview_is_open(app->overview) &&
                            !mutara_switcher_is_open(app->switcher) &&
                            mutara_super_tap_on_key_release(
                                &app->super_tap, is_super, now_us, 450000
                            )) {
                            trigger_primary_app_menu(app);
                        }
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
    int major = 2, minor = 4;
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
    app->xi_swipe_supported = (major > 2) || (major == 2 && minor >= 4);
    app->xi_swipe_grabbed = false;
    memset(&app->xi_swipe_tracker, 0, sizeof(app->xi_swipe_tracker));
    if (app->xi_swipe_supported) {
        sync_xi_swipe_grab(app, true);
    }
    app->super_l_kc = super_kc;
    app->tab_kc = XKeysymToKeycode(xdpy, XK_Tab);
    KeySym ks_up = XStringToKeysym("XF86AudioRaiseVolume");
    KeySym ks_dn = XStringToKeysym("XF86AudioLowerVolume");
    KeySym ks_mt = XStringToKeysym("XF86AudioMute");
    app->audio_up_kc = ks_up ? XKeysymToKeycode(xdpy, ks_up) : 0;
    app->audio_down_kc = ks_dn ? XKeysymToKeycode(xdpy, ks_dn) : 0;
    app->audio_mute_kc = ks_mt ? XKeysymToKeycode(xdpy, ks_mt) : 0;
    memset(&app->super_tap, 0, sizeof(app->super_tap));
    g_unix_fd_add(ConnectionNumber(xdpy), G_IO_IN | G_IO_HUP | G_IO_ERR, on_xi_io_ready, app);
}

static void reload_desktop_ui_config(MutaraOsdApp *app) {
    if (!app) {
        return;
    }
    app->eff_ui = mutara_desktop_ui_load_effective(&app->raw_ui);
    sync_xi_swipe_grab(app, app->eff_ui.touchpad_gestures);
    if (app->gesture_watcher) {
        mutara_gesture_watcher_set_enabled(app->gesture_watcher, app->eff_ui.touchpad_gestures);
    }
    if (app->osd_win && gtk_widget_get_visible(app->osd_win)) {
        gtk_widget_queue_draw(app->osd_win);
    }
    if (app->popup_win && gtk_widget_get_visible(app->popup_win)) {
        gtk_widget_queue_draw(app->popup_win);
    }
    if (app->ws_pill_win && gtk_widget_get_visible(app->ws_pill_win)) {
        gtk_widget_queue_draw(app->ws_pill_win);
    }
    if (app->wifi_popup) {
        mutara_wifi_popup_set_style(app->wifi_popup, app->eff_ui.style);
    }
    if (app->launchpad) {
        mutara_launchpad_set_style(app->launchpad, app->eff_ui.style);
    }
    if (app->dock) {
        Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
        mutara_dock_apply_config(app->dock, dpy, &app->eff_ui);
    }
}

static gboolean on_cfg_inotify(gint fd, GIOCondition cond, gpointer user_data) {
    (void)cond;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    char buf[2048];
    bool changed = false;
    for (;;) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n > 0) {
            changed = true;
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    if (changed) {
        reload_desktop_ui_config(app);
    }
    return G_SOURCE_CONTINUE;
}

static void start_desktop_ui_watch(MutaraOsdApp *app) {
    app->cfg_inotify_fd = -1;
    app->cfg_inotify_wd = -1;
    reload_desktop_ui_config(app);

    char ui_path[512];
    if (!mutara_desktop_ui_default_path(ui_path, sizeof(ui_path))) {
        return;
    }
    gchar *dir = g_path_get_dirname(ui_path);
    if (!dir) {
        return;
    }
    (void)g_mkdir_with_parents(dir, 0755);

    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd >= 0) {
        int wd = inotify_add_watch(
            fd, dir, IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE | IN_DELETE
        );
        if (wd >= 0) {
            app->cfg_inotify_fd = fd;
            app->cfg_inotify_wd = wd;
            app->cfg_io_source = g_unix_fd_add(fd, G_IO_IN, on_cfg_inotify, app);
        } else {
            close(fd);
        }
    }
    g_free(dir);
}

static void on_overview_switch_cb(int target_ws, void *user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    if (!dpy || target_ws < 0) {
        return;
    }
    MutaraWorkspaceInfo info;
    memset(&info, 0, sizeof(info));
    bool has_info = mutara_x11_query_workspaces(dpy, &info);
    mutara_x11_switch_workspace(dpy, target_ws);
    mutara_ws_history_on_change(&app->ws_hist, target_ws);
    show_workspace_pill(
        app,
        target_ws,
        has_info ? info.count : 4,
        (has_info && target_ws < MUTARA_MAX_WORKSPACES) ? info.names[target_ws] : NULL
    );
}

static void on_switcher_empty_cb(int current_ws, int ws_count, void *user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    MutaraWorkspaceInfo info;
    memset(&info, 0, sizeof(info));
    bool has_info = dpy ? mutara_x11_query_workspaces(dpy, &info) : false;
    show_workspace_pill(
        app,
        current_ws,
        has_info ? info.count : ws_count,
        (has_info && current_ws >= 0 && current_ws < MUTARA_MAX_WORKSPACES) ? info.names[current_ws]
                                                                            : NULL
    );
}

static void on_gesture_action(MutaraSwipeAction action, void *user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (!app || app->preview_mode) {
        return;
    }
    if (!mutara_swipe_debounce_allow(
            &app->last_swipe_fire_us, (int64_t)g_get_monotonic_time(), 220000
        )) {
        return;
    }
    Display *dpy = app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    if (!dpy) {
        return;
    }

    switch (action) {
        case MUTARA_SWIPE_WS_NEXT:
        case MUTARA_SWIPE_WS_PREV: {
            int step = (action == MUTARA_SWIPE_WS_NEXT) ? +1 : -1;
            if (mutara_launchpad_is_open(app->launchpad)) {
                mutara_launchpad_close(app->launchpad);
            }
            if (mutara_overview_is_open(app->overview)) {
                mutara_overview_close(app->overview, false);
            }
            if (mutara_switcher_is_open(app->switcher)) {
                mutara_switcher_close(app->switcher, false);
            }
            MutaraWorkspaceInfo info;
            if (mutara_x11_query_workspaces(dpy, &info) && info.count > 0) {
                int target = mutara_workspace_cycle(info.current, info.count, step);
                mutara_x11_switch_workspace(dpy, target);
                mutara_ws_history_on_change(&app->ws_hist, target);
                show_workspace_pill(
                    app,
                    target,
                    info.count,
                    target < MUTARA_MAX_WORKSPACES ? info.names[target] : NULL
                );
            }
            break;
        }
        case MUTARA_SWIPE_OVERVIEW_OPEN:
            if (mutara_launchpad_is_open(app->launchpad)) {
                mutara_launchpad_close(app->launchpad);
            }
            if (mutara_switcher_is_open(app->switcher)) {
                mutara_switcher_close(app->switcher, false);
            }
            if (!mutara_overview_is_open(app->overview)) {
                mutara_overview_open(
                    app->overview, dpy, app->eff_ui.style, app->ws_hist.previous_ws, false
                );
            }
            break;
        case MUTARA_SWIPE_DOWN:
            if (mutara_launchpad_is_open(app->launchpad)) {
                mutara_launchpad_close(app->launchpad);
            } else if (mutara_overview_is_open(app->overview)) {
                mutara_overview_close(app->overview, false);
            } else {
                MutaraWorkspaceInfo info;
                if (mutara_x11_query_workspaces(dpy, &info) && info.count > 0) {
                    if (!app->ws_hist.initialized) {
                        mutara_ws_history_init(&app->ws_hist, info.current);
                    }
                    int target = mutara_ws_history_toggle_target(&app->ws_hist);
                    if (target >= info.count) {
                        target = info.current;
                    }
                    mutara_x11_switch_workspace(dpy, target);
                    mutara_ws_history_on_change(&app->ws_hist, target);
                    show_workspace_pill(
                        app,
                        target,
                        info.count,
                        target < MUTARA_MAX_WORKSPACES ? info.names[target] : NULL
                    );
                }
            }
            break;
        default:
            break;
    }
}

static bool g_wm_grab_error = false;
static int on_wm_x11_error(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    g_wm_grab_error = true;
    return 0;
}

static void grab_key_variants(Display *dpy, Window root, KeyCode kc, unsigned int mods) {
    if (kc == 0) {
        return;
    }
    const unsigned int lock_masks[4] = {0U, LockMask, Mod2Mask, LockMask | Mod2Mask};
    for (int i = 0; i < 4; i++) {
        XGrabKey(dpy, kc, mods | lock_masks[i], root, True, GrabModeAsync, GrabModeAsync);
    }
}

static gboolean on_dock_wm_debounce(gpointer user_data) {
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    app->dock_wm_debounce_id = 0;
    if (app->dock && app->wm_dpy) {
        mutara_dock_notify_wm_event(app->dock, app->wm_dpy);
    }
    return G_SOURCE_REMOVE;
}

static void schedule_dock_wm_refresh(MutaraOsdApp *app) {
    if (!app || !app->dock || app->preview_mode) {
        return;
    }
    if (app->dock_wm_debounce_id == 0) {
        app->dock_wm_debounce_id = g_timeout_add(35, on_dock_wm_debounce, app);
    }
}

static gboolean on_wm_io_ready(gint fd, GIOCondition cond, gpointer user_data) {
    (void)fd;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (!app->wm_dpy || (cond & (G_IO_HUP | G_IO_ERR))) {
        app->wm_io_source = 0;
        return G_SOURCE_REMOVE;
    }

    while (XPending(app->wm_dpy) > 0) {
        XEvent ev;
        XNextEvent(app->wm_dpy, &ev);
        if (ev.type == PropertyNotify) {
            if (ev.xproperty.atom == app->atom_cur_desktop) {
                MutaraWorkspaceInfo info;
                if (mutara_x11_query_workspaces(app->wm_dpy, &info)) {
                    int old_ws = app->ws_hist.initialized ? app->ws_hist.current_ws : info.current;
                    if (!app->ws_hist.initialized) {
                        mutara_ws_history_init(&app->ws_hist, info.current);
                    } else if (info.current != old_ws) {
                        mutara_ws_history_on_change(&app->ws_hist, info.current);
                        show_workspace_pill(
                            app,
                            info.current,
                            info.count,
                            info.current < MUTARA_MAX_WORKSPACES ? info.names[info.current] : NULL
                        );
                    }
                }
                if (app->dock) {
                    mutara_dock_notify_wm_event(app->dock, app->wm_dpy);
                }
            } else if (app->dock &&
                       (ev.xproperty.atom == app->atom_client_list ||
                        ev.xproperty.atom == app->atom_client_stack ||
                        ev.xproperty.atom == app->atom_active_win ||
                        ev.xproperty.atom == app->atom_showing_desk)) {
                mutara_dock_notify_wm_event(app->dock, app->wm_dpy);
            }
        } else if (app->dock &&
                   (ev.type == ConfigureNotify || ev.type == MapNotify ||
                    ev.type == UnmapNotify || ev.type == DestroyNotify)) {
            schedule_dock_wm_refresh(app);
        } else if (ev.type == KeyPress && app->tab_kc != 0 && ev.xkey.keycode == app->tab_kc) {
            XUngrabKeyboard(app->wm_dpy, CurrentTime);
            XSync(app->wm_dpy, False);

            bool has_super = (ev.xkey.state & Mod4Mask) != 0;
            bool has_alt = (ev.xkey.state & Mod1Mask) != 0;
            bool has_shift = (ev.xkey.state & ShiftMask) != 0;

            if (has_super && !has_alt) {
                app->super_tap.chorded = true;
                if (mutara_launchpad_is_open(app->launchpad)) {
                    mutara_launchpad_close(app->launchpad);
                }
                if (mutara_switcher_is_open(app->switcher)) {
                    mutara_switcher_close(app->switcher, false);
                }
                if (mutara_overview_is_open(app->overview)) {
                    mutara_overview_step(app->overview, has_shift ? -1 : +1);
                } else {
                    mutara_overview_open(
                        app->overview,
                        app->wm_dpy,
                        app->eff_ui.style,
                        app->ws_hist.previous_ws,
                        false
                    );
                }
            } else if (has_alt) {
                if (mutara_launchpad_is_open(app->launchpad)) {
                    mutara_launchpad_close(app->launchpad);
                }
                if (mutara_overview_is_open(app->overview)) {
                    mutara_overview_close(app->overview, false);
                }
                mutara_switcher_open_or_step(
                    app->switcher,
                    app->wm_dpy,
                    app->eff_ui.style,
                    app->eff_ui.switcher_mode,
                    has_shift ? -1 : +1,
                    false
                );
            }
        }
    }
    return G_SOURCE_CONTINUE;
}

static void start_wm_watch_and_grabs(MutaraOsdApp *app) {
    Display *xdpy = XOpenDisplay(NULL);
    if (!xdpy) {
        return;
    }
    app->wm_dpy = xdpy;
    app->atom_cur_desktop = XInternAtom(xdpy, "_NET_CURRENT_DESKTOP", False);
    app->atom_client_list = XInternAtom(xdpy, "_NET_CLIENT_LIST", False);
    app->atom_client_stack = XInternAtom(xdpy, "_NET_CLIENT_LIST_STACKING", False);
    app->atom_active_win = XInternAtom(xdpy, "_NET_ACTIVE_WINDOW", False);
    app->atom_showing_desk = XInternAtom(xdpy, "_NET_SHOWING_DESKTOP", False);

    MutaraWorkspaceInfo info;
    if (mutara_x11_query_workspaces(xdpy, &info)) {
        mutara_ws_history_init(&app->ws_hist, info.current);
    } else {
        mutara_ws_history_init(&app->ws_hist, 0);
    }

    Window root = DefaultRootWindow(xdpy);
    KeyCode tab_kc = XKeysymToKeycode(xdpy, XK_Tab);
    if (app->tab_kc == 0) {
        app->tab_kc = tab_kc;
    }

    g_wm_grab_error = false;
    int (*prev_err)(Display *, XErrorEvent *) = XSetErrorHandler(on_wm_x11_error);
    XSelectInput(xdpy, root, PropertyChangeMask | SubstructureNotifyMask);
    grab_key_variants(xdpy, root, tab_kc, Mod1Mask);
    grab_key_variants(xdpy, root, tab_kc, Mod1Mask | ShiftMask);
    grab_key_variants(xdpy, root, tab_kc, Mod4Mask);
    grab_key_variants(xdpy, root, tab_kc, Mod4Mask | ShiftMask);
    XSync(xdpy, False);
    if (g_wm_grab_error) {
        static const char *const xfwm_props[4] = {
            "/xfwm4/custom/<Alt>Tab",
            "/xfwm4/custom/<Alt><Shift>Tab",
            "/xfwm4/custom/<Super>Tab",
            "/xfwm4/custom/<Super><Shift>Tab",
        };
        for (int i = 0; i < 4; i++) {
            const char *argv[] = {
                "xfconf-query", "-c", "xfce4-keyboard-shortcuts", "-p", xfwm_props[i], "-r", NULL
            };
            g_spawn_sync(
                NULL,
                (gchar **)argv,
                NULL,
                G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                NULL,
                NULL,
                NULL,
                NULL,
                NULL,
                NULL
            );
        }
        g_usleep(120000);
        g_wm_grab_error = false;
        grab_key_variants(xdpy, root, tab_kc, Mod1Mask);
        grab_key_variants(xdpy, root, tab_kc, Mod1Mask | ShiftMask);
        grab_key_variants(xdpy, root, tab_kc, Mod4Mask);
        grab_key_variants(xdpy, root, tab_kc, Mod4Mask | ShiftMask);
        XSync(xdpy, False);
        if (g_wm_grab_error) {
            fprintf(
                stderr,
                "mutara-osd: hotkey grab conflict on Alt+Tab/Super+Tab (another WM holds key)\n"
            );
        }
    }
    XSetErrorHandler(prev_err);

    app->wm_io_source = g_unix_fd_add(
        ConnectionNumber(xdpy), G_IO_IN | G_IO_HUP | G_IO_ERR, on_wm_io_ready, app
    );
}

static gboolean on_ipc_io_ready(gint fd, GIOCondition cond, gpointer user_data) {
    (void)fd;
    MutaraOsdApp *app = (MutaraOsdApp *)user_data;
    if (!app->lock_dpy || (cond & (G_IO_HUP | G_IO_ERR))) {
        app->ipc_io_source = 0;
        return G_SOURCE_REMOVE;
    }
    while (XPending(app->lock_dpy) > 0) {
        XEvent ev;
        XNextEvent(app->lock_dpy, &ev);
        if (ev.type == ClientMessage && ev.xclient.message_type == app->atom_ipc_cmd) {
            long cmd = ev.xclient.data.l[0];
            if (cmd == MUTARA_IPC_CMD_OVERVIEW) {
                if (mutara_launchpad_is_open(app->launchpad)) {
                    mutara_launchpad_close(app->launchpad);
                }
                if (mutara_switcher_is_open(app->switcher)) {
                    mutara_switcher_close(app->switcher, false);
                }
                if (mutara_overview_is_open(app->overview)) {
                    mutara_overview_close(app->overview, false);
                } else {
                    Display *dpy =
                        app->wm_dpy ? app->wm_dpy : GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
                    mutara_overview_open(
                        app->overview, dpy, app->eff_ui.style, app->ws_hist.previous_ws, false
                    );
                }
            } else if (cmd == MUTARA_IPC_CMD_RELOAD_CFG) {
                reload_desktop_ui_config(app);
            } else if (cmd == MUTARA_IPC_CMD_LAUNCHPAD) {
                toggle_launchpad_overlay(app);
            } else if (cmd == MUTARA_IPC_CMD_APP_MENU) {
                trigger_primary_app_menu(app);
            } else if (cmd == MUTARA_IPC_CMD_LOCK_SCREEN) {
                lock_desktop_session(app);
            }
        }
    }
    return G_SOURCE_CONTINUE;
}

static void start_ipc_listener(MutaraOsdApp *app) {
    if (!app->lock_dpy || app->lock_win == None) {
        return;
    }
    app->atom_ipc_cmd = XInternAtom(app->lock_dpy, "_MUTARA_OSD_CMD", False);
    app->ipc_io_source = g_unix_fd_add(
        ConnectionNumber(app->lock_dpy), G_IO_IN | G_IO_HUP | G_IO_ERR, on_ipc_io_ready, app
    );
}

static bool send_daemon_ipc_cmd(long cmd) {
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) {
        return false;
    }
    Atom sel = XInternAtom(dpy, "_MUTARA_OSD_S0", False);
    Window owner = XGetSelectionOwner(dpy, sel);
    if (owner == None) {
        XCloseDisplay(dpy);
        return false;
    }
    Atom msg_atom = XInternAtom(dpy, "_MUTARA_OSD_CMD", False);
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = owner;
    ev.xclient.message_type = msg_atom;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = cmd;
    ev.xclient.data.l[1] = 0;
    XSendEvent(dpy, owner, False, NoEventMask, &ev);
    XSync(dpy, False);
    XCloseDisplay(dpy);
    return true;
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

    app->ws_pill_win = create_frosted_window(
        GTK_WINDOW_POPUP,
        GDK_WINDOW_TYPE_HINT_NOTIFICATION,
        WS_PILL_WIN_W,
        WS_PILL_WIN_H,
        false
    );
    g_signal_connect(app->ws_pill_win, "draw", G_CALLBACK(on_draw_ws_pill), app);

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

    app->overview = mutara_overview_create(on_overview_switch_cb, app);
    app->switcher = mutara_switcher_create(on_switcher_empty_cb, app);
    app->launchpad = mutara_launchpad_create();
    app->dock = mutara_dock_create(on_dock_launchpad_toggle_cb, on_dock_is_obscured_cb, app);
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
    mutara_add_rounded_rect_path(cr, box_x, box_y, 330.0, 96.0, 12.0);
    cairo_set_source_rgb(cr, 20.0 / 255.0, 24.0 / 255.0, 33.0 / 255.0);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgb(cr, 56.0 / 255.0, 66.0 / 255.0, 82.0 / 255.0);
    cairo_stroke(cr);

    mutara_draw_pango_text(
        cr,
        "Inter 10",
        "Ask anything, @ to mention, / for workflows...",
        box_x + 18.0,
        box_y + 38.0,
        290.0,
        PANGO_ALIGN_LEFT,
        false,
        148.0 / 255.0,
        163.0 / 255.0,
        184.0 / 255.0
    );
    mutara_draw_pango_text(
        cr,
        "Inter 9",
        "Orchestrator Gemini Carbon High",
        box_x + 18.0,
        box_y + 68.0,
        290.0,
        PANGO_ALIGN_LEFT,
        false,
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
    MutaraVisualStyle style,
    int pct,
    bool muted,
    const char *out_path
) {
    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    paint_preview_backdrop_window(mon.width, mon.height);

    MutaraOsdApp app;
    memset(&app, 0, sizeof(app));
    app.preview_mode = true;
    app.has_backlight = true;
    app.popup_pct = pct;
    app.eff_ui.style = style;
    app.eff_ui.switcher_mode = MUTARA_SWITCHER_LIVE_PREVIEW;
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
        mutara_capture_frosted_backdrop(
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
        mutara_apply_rounded_window_shape(
            app.popup_win, MUTARA_POPUP_WIDTH, MUTARA_POPUP_HEIGHT, MUTARA_POPUP_RADIUS
        );
        if (gtk_widget_get_window(app.popup_win)) {
            gdk_window_move(gtk_widget_get_window(app.popup_win), win_px, win_py);
        }
        show_osd_pill(&app, OSD_KIND_BRIGHTNESS, pct, false);
    } else if (strcmp(mode, "overview") == 0) {
        mutara_overview_populate_preview_mock(app.overview, style);
    } else if (strcmp(mode, "switcher-compact") == 0) {
        mutara_switcher_populate_preview_mock(app.switcher, style, MUTARA_SWITCHER_COMPACT);
    } else if (strcmp(mode, "switcher-live") == 0) {
        mutara_switcher_populate_preview_mock(app.switcher, style, MUTARA_SWITCHER_LIVE_PREVIEW);
    } else if (strcmp(mode, "wifi-on") == 0 || strcmp(mode, "wifi-off") == 0) {
        app.wifi_popup = mutara_wifi_popup_create();
        mutara_wifi_popup_populate_preview_mock(
            app.wifi_popup, style, strcmp(mode, "wifi-on") == 0
        );
    } else if (strcmp(mode, "launchpad") == 0) {
        mutara_launchpad_populate_preview_mock(app.launchpad, style);
    } else if (strcmp(mode, "dock") == 0) {
        mutara_dock_populate_preview_mock(app.dock, style);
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
        mutara_dock_destroy(app.dock);
        mutara_launchpad_destroy(app.launchpad);
        mutara_wifi_popup_destroy(app.wifi_popup);
        mutara_overview_destroy(app.overview);
        mutara_switcher_destroy(app.switcher);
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
        mutara_dock_destroy(app.dock);
        mutara_launchpad_destroy(app.launchpad);
        mutara_wifi_popup_destroy(app.wifi_popup);
        mutara_overview_destroy(app.overview);
        mutara_switcher_destroy(app.switcher);
        return 1;
    }
    g_object_unref(pb);
    if (app.osd_raw_bg) {
        cairo_surface_destroy(app.osd_raw_bg);
        app.osd_raw_bg = NULL;
    }
    if (app.osd_blur_bg) {
        cairo_surface_destroy(app.osd_blur_bg);
        app.osd_blur_bg = NULL;
    }
    if (app.popup_raw_bg) {
        cairo_surface_destroy(app.popup_raw_bg);
        app.popup_raw_bg = NULL;
    }
    if (app.popup_blur_bg) {
        cairo_surface_destroy(app.popup_blur_bg);
        app.popup_blur_bg = NULL;
    }
    mutara_dock_destroy(app.dock);
    mutara_launchpad_destroy(app.launchpad);
    mutara_wifi_popup_destroy(app.wifi_popup);
    mutara_overview_destroy(app.overview);
    mutara_switcher_destroy(app.switcher);
    return 0;
}

static int cmd_apply_desktop_style(void) {
    const char *env_bin = getenv("MUTARA_PROFILE_BIN");
    char local_bin[512];
    const char *home = getenv("HOME");
    if (home && home[0] != '\0') {
        snprintf(local_bin, sizeof(local_bin), "%s/.local/bin/mutara-profile", home);
    } else {
        local_bin[0] = '\0';
    }

    const char *prof_bin = "mutara-profile";
    if (env_bin && access(env_bin, X_OK) == 0) {
        prof_bin = env_bin;
    } else if (local_bin[0] && access(local_bin, X_OK) == 0) {
        prof_bin = local_bin;
    } else if (access("/usr/local/bin/mutara-profile", X_OK) == 0) {
        prof_bin = "/usr/local/bin/mutara-profile";
    }

    gchar *argv[] = {(gchar *)prof_bin, "sync-ui", NULL};
    gint status = 1;
    if (!g_spawn_sync(
            NULL,
            argv,
            NULL,
            G_SPAWN_SEARCH_PATH,
            NULL,
            NULL,
            NULL,
            NULL,
            &status,
            NULL
        ) ||
        status != 0) {
        fprintf(stderr, "mutara-osd: failed to sync desktop UI style via '%s'\n", prof_bin);
        return 1;
    }

    (void)send_daemon_ipc_cmd(MUTARA_IPC_CMD_RELOAD_CFG);
    return 0;
}

static MutaraVisualStyle parse_preview_style(const char *arg) {
    if (arg && strcmp(arg, "solid") == 0) {
        return MUTARA_STYLE_SOLID;
    }
    return MUTARA_STYLE_GLASS;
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
        if (strcmp(argv[1], "--workspace-overview") == 0) {
            return send_daemon_ipc_cmd(MUTARA_IPC_CMD_OVERVIEW) ? 0 : 1;
        }
        if (strcmp(argv[1], "--launchpad") == 0) {
            return send_daemon_ipc_cmd(MUTARA_IPC_CMD_LAUNCHPAD) ? 0 : 1;
        }
        if (strcmp(argv[1], "--lock-screen") == 0) {
            return send_daemon_ipc_cmd(MUTARA_IPC_CMD_LOCK_SCREEN) ? 0 : 1;
        }
        if (strcmp(argv[1], "--reload-config") == 0) {
            return send_daemon_ipc_cmd(MUTARA_IPC_CMD_RELOAD_CFG) ? 0 : 0;
        }
        if (strcmp(argv[1], "--app-menu") == 0) {
            if (send_daemon_ipc_cmd(MUTARA_IPC_CMD_APP_MENU)) {
                return 0;
            }
            const char *whisker_argv[] = {"xfce4-popup-whiskermenu", NULL};
            run_detached_cmd(whisker_argv);
            return 0;
        }
        if (strcmp(argv[1], "--apply-desktop-style") == 0) {
            return cmd_apply_desktop_style();
        }
    }

    gtk_init(&argc, &argv);

    if (argc >= 4 && strcmp(argv[1], "--preview-osd-brightness") == 0) {
        return run_preview_screenshot(
            "brightness", MUTARA_STYLE_GLASS, atoi(argv[2]), false, argv[3]
        );
    }
    if (argc >= 5 && strcmp(argv[1], "--preview-osd-volume") == 0) {
        return run_preview_screenshot(
            "volume", MUTARA_STYLE_GLASS, atoi(argv[2]), atoi(argv[3]) != 0, argv[4]
        );
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-popup-slider") == 0) {
        return run_preview_screenshot("popup", MUTARA_STYLE_GLASS, atoi(argv[2]), false, argv[3]);
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-workspace-overview") == 0) {
        return run_preview_screenshot(
            "overview", parse_preview_style(argv[2]), 0, false, argv[3]
        );
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-switcher-compact") == 0) {
        return run_preview_screenshot(
            "switcher-compact", parse_preview_style(argv[2]), 0, false, argv[3]
        );
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-switcher-live") == 0) {
        return run_preview_screenshot(
            "switcher-live", parse_preview_style(argv[2]), 0, false, argv[3]
        );
    }
    if (argc >= 5 && strcmp(argv[1], "--preview-wifi-popup") == 0) {
        bool wifi_on = strcmp(argv[3], "off") != 0 && strcmp(argv[3], "0") != 0;
        return run_preview_screenshot(
            wifi_on ? "wifi-on" : "wifi-off", parse_preview_style(argv[2]), 0, false, argv[4]
        );
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-launchpad") == 0) {
        return run_preview_screenshot(
            "launchpad", parse_preview_style(argv[2]), 0, false, argv[3]
        );
    }
    if (argc >= 4 && strcmp(argv[1], "--preview-dock") == 0) {
        return run_preview_screenshot(
            "dock", parse_preview_style(argv[2]), 0, false, argv[3]
        );
    }
    if (argc >= 2 && strcmp(argv[1], "--daemon") != 0) {
        fprintf(stderr, "mutara-osd: unknown or incomplete option '%s'\n", argv[1]);
        return 2;
    }

    Display *lock_dpy = NULL;
    Window lock_win = None;
    if (!acquire_single_instance_lock(&lock_dpy, &lock_win)) {
        return 0;
    }

    MutaraOsdApp app;
    memset(&app, 0, sizeof(app));
    app.lock_dpy = lock_dpy;
    app.lock_win = lock_win;
    app.sleep_inhibit_fd = -1;

    start_backlight_watch(&app);
    start_pulse_watch(&app);
    init_osd_windows(&app);
    start_wm_watch_and_grabs(&app);
    start_desktop_ui_watch(&app);
    start_super_tap_watch(&app);
    sync_xi_swipe_grab(&app, app.eff_ui.touchpad_gestures);
    start_ipc_listener(&app);
    start_logind_sleep_watch(&app);
    /* Always run direct libinput touchpad watcher alongside XInput 2.4 because
     * xserver-xorg-input-libinput 1.2.x accepts XIGrabSwipeGestureBegin without emitting XI_GestureSwipe*. */
    app.gesture_watcher = mutara_gesture_watcher_start(
        on_gesture_action, &app, app.eff_ui.touchpad_gestures
    );

    app.wifi_popup = mutara_wifi_popup_create();
    mutara_wifi_popup_start_tray(app.wifi_popup, app.eff_ui.style);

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

    if (app.dock_wm_debounce_id != 0) {
        g_source_remove(app.dock_wm_debounce_id);
        app.dock_wm_debounce_id = 0;
    }
    release_sleep_inhibitor(&app);
    if (app.sys_bus) {
        if (app.logind_sleep_sub_id != 0) {
            g_dbus_connection_signal_unsubscribe(app.sys_bus, app.logind_sleep_sub_id);
            app.logind_sleep_sub_id = 0;
        }
        if (app.logind_unlock_sub_id != 0) {
            g_dbus_connection_signal_unsubscribe(app.sys_bus, app.logind_unlock_sub_id);
            app.logind_unlock_sub_id = 0;
        }
        g_object_unref(app.sys_bus);
        app.sys_bus = NULL;
    }
    if (app.lock_shield_win) {
        gtk_widget_destroy(app.lock_shield_win);
        app.lock_shield_win = NULL;
    }
    mutara_gesture_watcher_stop(app.gesture_watcher);
    mutara_dock_destroy(app.dock);
    mutara_launchpad_destroy(app.launchpad);
    mutara_wifi_popup_destroy(app.wifi_popup);
    mutara_overview_destroy(app.overview);
    mutara_switcher_destroy(app.switcher);
    if (app.cfg_io_source != 0) {
        g_source_remove(app.cfg_io_source);
        app.cfg_io_source = 0;
    }
    if (app.cfg_inotify_fd >= 0) {
        if (app.cfg_inotify_wd >= 0) {
            inotify_rm_watch(app.cfg_inotify_fd, app.cfg_inotify_wd);
        }
        close(app.cfg_inotify_fd);
        app.cfg_inotify_fd = -1;
    }
    if (app.osd_raw_bg) {
        cairo_surface_destroy(app.osd_raw_bg);
        app.osd_raw_bg = NULL;
    }
    if (app.osd_blur_bg) {
        cairo_surface_destroy(app.osd_blur_bg);
        app.osd_blur_bg = NULL;
    }
    if (app.popup_raw_bg) {
        cairo_surface_destroy(app.popup_raw_bg);
        app.popup_raw_bg = NULL;
    }
    if (app.popup_blur_bg) {
        cairo_surface_destroy(app.popup_blur_bg);
        app.popup_blur_bg = NULL;
    }
    if (app.tray_icon) {
        g_object_unref(app.tray_icon);
        app.tray_icon = NULL;
    }
    if (app.wm_dpy) {
        XCloseDisplay(app.wm_dpy);
    }
    if (app.xi_dpy) {
        XCloseDisplay(app.xi_dpy);
    }
    if (lock_dpy) {
        if (lock_win != None) {
            XDestroyWindow(lock_dpy, lock_win);
        }
        XCloseDisplay(lock_dpy);
    }
    return 0;
}

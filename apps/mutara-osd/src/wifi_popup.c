/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "wifi_popup.h"
#include "wifi_core.h"
#include "x11_windows.h"

#include <cairo.h>
#include <gio/gio.h>
#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define WIFI_CARD_W 340
#define WIFI_CARD_RADIUS 14.0
#define WIFI_MONITOR_DEBOUNCE_MS 350
#define WIFI_MONITOR_RETRY_SECONDS 15

struct MutaraWifiPopup {
    MutaraVisualStyle style;
    bool preview_mode;
    bool wifi_enabled;
    bool busy;
    bool scan_in_flight;
    bool queued_force_rescan;

    MutaraNetDeviceSummary dev_sum;
    char saved_ssids[32][MUTARA_WIFI_SSID_CAP];
    int saved_count;
    MutaraWifiAp aps[MUTARA_WIFI_MAX_APS];
    int ap_count;

    char pending_pwd_ssid[MUTARA_WIFI_SSID_CAP];
    char status_msg[192];
    bool status_is_error;

    GtkWidget *win;
    GtkWidget *root_box;
    GtkWidget *hdr_icon;
    GtkWidget *title_lbl;
    GtkWidget *sub_lbl;
    GtkWidget *toggle_btn;

    GtkWidget *active_card;
    GtkWidget *active_ssid_lbl;
    GtkWidget *active_meta_lbl;
    GtkWidget *disconnect_btn;

    GtkWidget *status_lbl;

    GtkWidget *list_scroll;
    GtkWidget *ap_list_box;
    GtkWidget *off_box;
    GtkWidget *off_sub_lbl;

    GtkWidget *pwd_box;
    GtkWidget *pwd_title_lbl;
    GtkWidget *pwd_entry;
    GtkWidget *pwd_show_btn;
    GtkWidget *pwd_connect_btn;

    GtkWidget *rescan_btn;

    cairo_surface_t *raw_bg;
    cairo_surface_t *blur_bg;
    int last_alloc_w;
    int last_alloc_h;

    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GtkStatusIcon *tray_icon;
    G_GNUC_END_IGNORE_DEPRECATIONS

    GSubprocess *monitor_proc;
    GDataInputStream *monitor_stream;
    guint monitor_debounce_id;
    guint monitor_retry_id;
    GCancellable *cancellable;
};

static const char *WIFI_POPUP_CSS =
    ".mutara-wifi-title { color: #F1F5F9; font-weight: 600; font-size: 13px; }\n"
    ".mutara-wifi-sub { color: #94A3B8; font-size: 11px; }\n"
    ".mutara-wifi-status-info { color: #38BDF8; font-size: 11px; font-weight: 500; }\n"
    ".mutara-wifi-status-err { color: #F87171; font-size: 11px; font-weight: 500; }\n"
    ".mutara-wifi-btn {\n"
    "  background-image: none;\n"
    "  background-color: #182235;\n"
    "  color: #F1F5F9;\n"
    "  border: 1px solid #334155;\n"
    "  border-radius: 6px;\n"
    "  padding: 4px 10px;\n"
    "  min-height: 26px;\n"
    "  font-size: 12px;\n"
    "  font-weight: 500;\n"
    "  box-shadow: none;\n"
    "}\n"
    ".mutara-wifi-btn:hover { background-color: #1E293B; border-color: #94A3B8; }\n"
    ".mutara-wifi-btn:disabled { opacity: 0.45; color: #64748B; }\n"
    ".mutara-wifi-btn-primary {\n"
    "  background-image: none;\n"
    "  background-color: #2563EB;\n"
    "  color: #F8FAFC;\n"
    "  border: 1px solid #3B82F6;\n"
    "  border-radius: 6px;\n"
    "  padding: 4px 12px;\n"
    "  min-height: 26px;\n"
    "  font-size: 12px;\n"
    "  font-weight: 600;\n"
    "  box-shadow: none;\n"
    "}\n"
    ".mutara-wifi-btn-primary:hover { background-color: #3B82F6; }\n"
    ".mutara-wifi-btn-disable {\n"
    "  background-image: none;\n"
    "  background-color: #182235;\n"
    "  color: #F1F5F9;\n"
    "  border: 1px solid #475569;\n"
    "  border-radius: 6px;\n"
    "  padding: 4px 10px;\n"
    "  min-height: 26px;\n"
    "  font-size: 12px;\n"
    "  font-weight: 600;\n"
    "  box-shadow: none;\n"
    "}\n"
    ".mutara-wifi-btn-disable:hover { background-color: rgba(220, 38, 38, 0.22); border-color: #EF4444; color: #FCA5A5; }\n"
    ".mutara-wifi-active-card {\n"
    "  background-color: rgba(37, 99, 235, 0.16);\n"
    "  border: 1px solid rgba(59, 130, 246, 0.50);\n"
    "  border-radius: 8px;\n"
    "  padding: 8px 10px;\n"
    "}\n"
    ".mutara-wifi-ap-btn {\n"
    "  background-image: none;\n"
    "  background-color: rgba(24, 34, 53, 0.78);\n"
    "  color: #F1F5F9;\n"
    "  border: 1px solid rgba(51, 65, 85, 0.65);\n"
    "  border-radius: 8px;\n"
    "  padding: 6px 10px;\n"
    "  min-height: 34px;\n"
    "  box-shadow: none;\n"
    "}\n"
    ".mutara-wifi-ap-btn:hover {\n"
    "  background-color: #1E293B;\n"
    "  border-color: #3B82F6;\n"
    "}\n"
    ".mutara-wifi-ap-active {\n"
    "  background-color: rgba(16, 185, 129, 0.12);\n"
    "  border-color: rgba(16, 185, 129, 0.48);\n"
    "}\n"
    ".mutara-wifi-pill-ok {\n"
    "  background-color: rgba(16, 185, 129, 0.20);\n"
    "  color: #34D399;\n"
    "  border-radius: 4px;\n"
    "  padding: 1px 6px;\n"
    "  font-size: 10px;\n"
    "  font-weight: 600;\n"
    "}\n"
    ".mutara-wifi-pill-saved {\n"
    "  background-color: rgba(6, 182, 212, 0.18);\n"
    "  color: #22D3EE;\n"
    "  border-radius: 4px;\n"
    "  padding: 1px 6px;\n"
    "  font-size: 10px;\n"
    "  font-weight: 600;\n"
    "}\n"
    ".mutara-wifi-pwd-box {\n"
    "  background-color: rgba(17, 24, 39, 0.92);\n"
    "  border: 1px solid #3B82F6;\n"
    "  border-radius: 8px;\n"
    "  padding: 8px 10px;\n"
    "}\n"
    ".mutara-wifi-entry {\n"
    "  background-image: none;\n"
    "  background-color: #0B0F19;\n"
    "  color: #F1F5F9;\n"
    "  border: 1px solid #334155;\n"
    "  border-radius: 6px;\n"
    "  padding: 0 8px;\n"
    "  min-height: 28px;\n"
    "  font-size: 12px;\n"
    "}\n"
    ".mutara-wifi-entry:focus { border-color: #3B82F6; }\n"
    ".mutara-wifi-off-card {\n"
    "  background-color: rgba(24, 34, 53, 0.60);\n"
    "  border: 1px solid rgba(51, 65, 85, 0.55);\n"
    "  border-radius: 8px;\n"
    "  padding: 18px 12px;\n"
    "}\n"
    ".mutara-wifi-sep { background-color: rgba(148, 163, 184, 0.18); min-height: 1px; }\n"
    ".mutara-wifi-scroll, .mutara-wifi-scroll viewport { background-color: transparent; border: none; }\n";

static void ensure_wifi_css_loaded(void) {
    static bool loaded = false;
    if (loaded) {
        return;
    }
    loaded = true;
    GdkScreen *scr = gdk_screen_get_default();
    if (!scr) {
        return;
    }
    GtkCssProvider *prov = gtk_css_provider_new();
    gtk_css_provider_load_from_data(prov, WIFI_POPUP_CSS, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        scr, GTK_STYLE_PROVIDER(prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(prov);
}

static void draw_wifi_arcs_icon(
    cairo_t *cr,
    double cx,
    double cy,
    double scale,
    bool enabled,
    bool connected,
    int signal_pct
) {
    cairo_save(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 1.55 * scale);

    double base_y = cy + 4.4 * scale;
    double radii[3] = {3.2 * scale, 6.0 * scale, 8.8 * scale};
    int thresholds[3] = {20, 50, 75};

    for (int i = 0; i < 3; i++) {
        if (!enabled) {
            cairo_set_source_rgba(cr, 100.0 / 255.0, 116.0 / 255.0, 139.0 / 255.0, 0.55);
        } else if (connected && signal_pct >= thresholds[i]) {
            cairo_set_source_rgb(cr, 241.0 / 255.0, 245.0 / 255.0, 249.0 / 255.0);
        } else if (connected) {
            cairo_set_source_rgba(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0, 0.40);
        } else {
            cairo_set_source_rgb(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0);
        }
        cairo_new_sub_path(cr);
        cairo_arc(cr, cx, base_y, radii[i], -M_PI * 0.75, -M_PI * 0.25);
        cairo_stroke(cr);
    }

    if (!enabled) {
        cairo_set_source_rgba(cr, 100.0 / 255.0, 116.0 / 255.0, 139.0 / 255.0, 0.70);
    } else if (connected) {
        cairo_set_source_rgb(cr, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0);
    } else {
        cairo_set_source_rgb(cr, 148.0 / 255.0, 163.0 / 255.0, 184.0 / 255.0);
    }
    cairo_arc(cr, cx, base_y, 1.35 * scale, 0.0, 2.0 * M_PI);
    cairo_fill(cr);

    if (!enabled) {
        cairo_set_line_width(cr, 1.7 * scale);
        cairo_set_source_rgb(cr, 239.0 / 255.0, 68.0 / 255.0, 68.0 / 255.0);
        cairo_move_to(cr, cx - 5.5 * scale, cy - 5.0 * scale);
        cairo_line_to(cr, cx + 5.5 * scale, cy + 5.5 * scale);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}

static GdkPixbuf *render_wifi_tray_pixbuf(int size, bool enabled, bool connected, int signal_pct) {
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    draw_wifi_arcs_icon(
        cr,
        (double)size * 0.5,
        (double)size * 0.5,
        (double)size / 18.0,
        enabled,
        connected,
        signal_pct
    );
    cairo_destroy(cr);
    GdkPixbuf *pb = gdk_pixbuf_get_from_surface(surf, 0, 0, size, size);
    cairo_surface_destroy(surf);
    return pb;
}

static void update_wifi_tray_icon(MutaraWifiPopup *wp) {
    if (!wp || !wp->tray_icon) {
        return;
    }
    int active_sig = 85;
    for (int i = 0; i < wp->ap_count; i++) {
        if (wp->aps[i].in_use) {
            active_sig = wp->aps[i].signal;
            break;
        }
    }
    GdkPixbuf *pb = render_wifi_tray_pixbuf(
        16, wp->wifi_enabled, wp->dev_sum.wifi_connected, active_sig
    );
    char tip[256];
    if (!wp->wifi_enabled) {
        if (wp->dev_sum.ethernet_connected) {
            snprintf(tip, sizeof(tip), "Network: Ethernet (%s) • Wi-Fi Off", wp->dev_sum.ethernet_device);
        } else {
            snprintf(tip, sizeof(tip), "Wi-Fi: Disabled (click to enable)");
        }
    } else if (wp->dev_sum.wifi_connected) {
        snprintf(tip, sizeof(tip), "Wi-Fi: Connected to %s (%d%%)", wp->dev_sum.active_ssid, active_sig);
    } else if (wp->dev_sum.ethernet_connected) {
        snprintf(tip, sizeof(tip), "Ethernet: %s • Wi-Fi On", wp->dev_sum.ethernet_device);
    } else {
        snprintf(tip, sizeof(tip), "Wi-Fi: On (Not connected)");
    }
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_status_icon_set_from_pixbuf(wp->tray_icon, pb);
    gtk_status_icon_set_tooltip_text(wp->tray_icon, tip);
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_object_unref(pb);
}

static gboolean on_draw_hdr_wifi_icon(GtkWidget *w, cairo_t *cr, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    int sig = wp->dev_sum.wifi_connected ? 90 : 0;
    for (int i = 0; i < wp->ap_count; i++) {
        if (wp->aps[i].in_use) {
            sig = wp->aps[i].signal;
            break;
        }
    }
    draw_wifi_arcs_icon(
        cr, (double)aw * 0.5, (double)ah * 0.5, 1.0, wp->wifi_enabled, wp->dev_sum.wifi_connected, sig
    );
    return FALSE;
}

static gboolean on_draw_signal_bars(GtkWidget *w, cairo_t *cr, gpointer user_data) {
    int signal = GPOINTER_TO_INT(user_data);
    int bars = (signal >= 75) ? 4 : (signal >= 50 ? 3 : (signal >= 25 ? 2 : 1));
    double heights[4] = {4.0, 7.0, 10.0, 13.0};
    for (int i = 0; i < 4; i++) {
        double bx = 1.0 + (double)i * 3.8;
        double bh = heights[i];
        double by = 14.5 - bh;
        mutara_add_rounded_rect_path(cr, bx, by, 2.5, bh, 1.0);
        if (i < bars) {
            cairo_set_source_rgb(cr, 56.0 / 255.0, 189.0 / 255.0, 248.0 / 255.0);
        } else {
            cairo_set_source_rgba(cr, 71.0 / 255.0, 85.0 / 255.0, 105.0 / 255.0, 0.45);
        }
        cairo_fill(cr);
    }
    (void)w;
    return FALSE;
}

static void refresh_wifi_state_async(MutaraWifiPopup *wp, bool force_rescan);
static void rebuild_wifi_popup_ui(MutaraWifiPopup *wp);

typedef struct {
    MutaraWifiPopup *wp;
    char action_desc[128];
    bool refresh_after;
} WifiCmdCtx;

static void on_nmcli_action_done(GObject *src, GAsyncResult *res, gpointer user_data) {
    WifiCmdCtx *ctx = (WifiCmdCtx *)user_data;
    GSubprocess *proc = G_SUBPROCESS(src);
    GError *err = NULL;
    char *out_buf = NULL;
    char *err_buf = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(proc, res, &out_buf, &err_buf, &err);
    if (!ok && err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_error_free(err);
        g_free(out_buf);
        g_free(err_buf);
        free(ctx);
        return;
    }

    MutaraWifiPopup *wp = ctx->wp;
    wp->busy = false;
    bool proc_ok = ok && g_subprocess_get_successful(proc);
    if (!proc_ok) {
        const char *detail = (err_buf && err_buf[0]) ? err_buf : (out_buf && out_buf[0] ? out_buf : NULL);
        if (detail) {
            char clean[140];
            snprintf(clean, sizeof(clean), "%s", detail);
            char *nl = strpbrk(clean, "\r\n");
            if (nl) {
                *nl = '\0';
            }
            snprintf(wp->status_msg, sizeof(wp->status_msg), "%s", clean);
        } else {
            snprintf(wp->status_msg, sizeof(wp->status_msg), "%s failed", ctx->action_desc);
        }
        wp->status_is_error = true;
        rebuild_wifi_popup_ui(wp);
    } else {
        wp->status_msg[0] = '\0';
        wp->status_is_error = false;
        wp->pending_pwd_ssid[0] = '\0';
        if (wp->pwd_entry) {
            gtk_entry_set_text(GTK_ENTRY(wp->pwd_entry), "");
        }
    }

    if (ctx->refresh_after) {
        refresh_wifi_state_async(wp, false);
    }

    if (err) {
        g_error_free(err);
    }
    g_free(out_buf);
    g_free(err_buf);
    free(ctx);
}

static void run_nmcli_action_async(
    MutaraWifiPopup *wp,
    const char *const *argv,
    const char *status_banner,
    const char *desc
) {
    if (!wp || wp->preview_mode) {
        return;
    }
    GError *err = NULL;
    GSubprocess *proc = g_subprocess_newv(
        (const gchar *const *)argv,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
        &err
    );
    if (!proc) {
        snprintf(
            wp->status_msg,
            sizeof(wp->status_msg),
            "Failed launching nmcli: %s",
            err ? err->message : "error"
        );
        wp->status_is_error = true;
        if (err) {
            g_error_free(err);
        }
        rebuild_wifi_popup_ui(wp);
        return;
    }
    wp->busy = true;
    wp->status_is_error = false;
    snprintf(wp->status_msg, sizeof(wp->status_msg), "%s", status_banner ? status_banner : "Working...");
    rebuild_wifi_popup_ui(wp);

    WifiCmdCtx *ctx = calloc(1, sizeof(*ctx));
    ctx->wp = wp;
    snprintf(ctx->action_desc, sizeof(ctx->action_desc), "%s", desc ? desc : "Wi-Fi action");
    ctx->refresh_after = true;
    g_subprocess_communicate_utf8_async(proc, NULL, wp->cancellable, on_nmcli_action_done, ctx);
    g_object_unref(proc);
}

typedef struct {
    MutaraWifiPopup *wp;
    bool force_rescan;
    char *radio_out;
    char *devs_out;
    char *saved_out;
} WifiScanPollCtx;

static void free_scan_poll_ctx(WifiScanPollCtx *sc) {
    if (!sc) {
        return;
    }
    g_free(sc->radio_out);
    g_free(sc->devs_out);
    g_free(sc->saved_out);
    free(sc);
}

static void finish_scan_poll_cycle(MutaraWifiPopup *wp, WifiScanPollCtx *sc) {
    free_scan_poll_ctx(sc);
    if (!wp) {
        return;
    }
    wp->scan_in_flight = false;
    if (wp->queued_force_rescan) {
        wp->queued_force_rescan = false;
        refresh_wifi_state_async(wp, true);
    }
}

static void on_scan_step4_done(GObject *src, GAsyncResult *res, gpointer user_data) {
    WifiScanPollCtx *sc = (WifiScanPollCtx *)user_data;
    GSubprocess *proc = G_SUBPROCESS(src);
    GError *err = NULL;
    char *scan_out = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(proc, res, &scan_out, NULL, &err);
    if (!ok && err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_error_free(err);
        g_free(scan_out);
        free_scan_poll_ctx(sc);
        return;
    }
    if (err) {
        g_error_free(err);
    }

    MutaraWifiPopup *wp = sc->wp;
    const char *saved_ptrs[32];
    for (int i = 0; i < wp->saved_count; i++) {
        saved_ptrs[i] = wp->saved_ssids[i];
    }
    wp->ap_count = mutara_wifi_parse_scan_list(
        scan_out ? scan_out : "",
        saved_ptrs,
        wp->saved_count,
        wp->aps,
        MUTARA_WIFI_MAX_APS
    );
    if (sc->force_rescan && !wp->status_is_error) {
        wp->status_msg[0] = '\0';
        wp->busy = false;
    }
    update_wifi_tray_icon(wp);
    rebuild_wifi_popup_ui(wp);

    g_free(scan_out);
    finish_scan_poll_cycle(wp, sc);
}

static void on_scan_step3_saved_done(GObject *src, GAsyncResult *res, gpointer user_data) {
    WifiScanPollCtx *sc = (WifiScanPollCtx *)user_data;
    GSubprocess *proc = G_SUBPROCESS(src);
    GError *err = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(proc, res, &sc->saved_out, NULL, &err);
    if (!ok && err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_error_free(err);
        free_scan_poll_ctx(sc);
        return;
    }
    if (err) {
        g_error_free(err);
    }

    MutaraWifiPopup *wp = sc->wp;
    wp->saved_count = mutara_wifi_parse_saved_connections(
        sc->saved_out ? sc->saved_out : "", wp->saved_ssids, 32
    );

    if (!wp->wifi_enabled || (!gtk_widget_get_visible(wp->win) && !sc->force_rescan)) {
        if (!wp->wifi_enabled) {
            wp->ap_count = 0;
        }
        update_wifi_tray_icon(wp);
        rebuild_wifi_popup_ui(wp);
        finish_scan_poll_cycle(wp, sc);
        return;
    }

    const char *argv_scan[] = {
        "nmcli", "-t", "-e", "yes", "-f", "IN-USE,SSID,SECURITY,SIGNAL",
        "device", "wifi", "list", "--rescan", sc->force_rescan ? "yes" : "auto", NULL
    };
    GSubprocess *p4 = g_subprocess_newv(
        argv_scan, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL
    );
    if (!p4) {
        update_wifi_tray_icon(wp);
        rebuild_wifi_popup_ui(wp);
        finish_scan_poll_cycle(wp, sc);
        return;
    }
    g_subprocess_communicate_utf8_async(p4, NULL, wp->cancellable, on_scan_step4_done, sc);
    g_object_unref(p4);
}

static void on_scan_step2_devs_done(GObject *src, GAsyncResult *res, gpointer user_data) {
    WifiScanPollCtx *sc = (WifiScanPollCtx *)user_data;
    GSubprocess *proc = G_SUBPROCESS(src);
    GError *err = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(proc, res, &sc->devs_out, NULL, &err);
    if (!ok && err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_error_free(err);
        free_scan_poll_ctx(sc);
        return;
    }
    if (err) {
        g_error_free(err);
    }

    MutaraWifiPopup *wp = sc->wp;
    (void)mutara_wifi_parse_devices(sc->devs_out ? sc->devs_out : "", &wp->dev_sum);

    const char *argv_saved[] = {
        "nmcli", "-t", "-e", "yes", "-f", "NAME,TYPE", "connection", "show", NULL
    };
    GSubprocess *p3 = g_subprocess_newv(
        argv_saved, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL
    );
    if (!p3) {
        update_wifi_tray_icon(wp);
        rebuild_wifi_popup_ui(wp);
        finish_scan_poll_cycle(wp, sc);
        return;
    }
    g_subprocess_communicate_utf8_async(p3, NULL, wp->cancellable, on_scan_step3_saved_done, sc);
    g_object_unref(p3);
}

static void on_scan_step1_radio_done(GObject *src, GAsyncResult *res, gpointer user_data) {
    WifiScanPollCtx *sc = (WifiScanPollCtx *)user_data;
    GSubprocess *proc = G_SUBPROCESS(src);
    GError *err = NULL;
    gboolean ok = g_subprocess_communicate_utf8_finish(proc, res, &sc->radio_out, NULL, &err);
    if (!ok && err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_error_free(err);
        free_scan_poll_ctx(sc);
        return;
    }
    if (err) {
        g_error_free(err);
    }

    MutaraWifiPopup *wp = sc->wp;
    bool en = wp->wifi_enabled;
    if (sc->radio_out && mutara_wifi_parse_radio(sc->radio_out, &en)) {
        wp->wifi_enabled = en;
    }

    const char *argv_devs[] = {
        "nmcli", "-t", "-e", "yes", "-f", "DEVICE,TYPE,STATE,CONNECTION", "device", "status", NULL
    };
    GSubprocess *p2 = g_subprocess_newv(
        argv_devs, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL
    );
    if (!p2) {
        update_wifi_tray_icon(wp);
        rebuild_wifi_popup_ui(wp);
        finish_scan_poll_cycle(wp, sc);
        return;
    }
    g_subprocess_communicate_utf8_async(p2, NULL, wp->cancellable, on_scan_step2_devs_done, sc);
    g_object_unref(p2);
}

static void refresh_wifi_state_async(MutaraWifiPopup *wp, bool force_rescan) {
    if (!wp || wp->preview_mode) {
        return;
    }
    if (wp->scan_in_flight) {
        if (force_rescan) {
            wp->queued_force_rescan = true;
        }
        return;
    }
    const char *argv_radio[] = {"nmcli", "radio", "wifi", NULL};
    GSubprocess *p1 = g_subprocess_newv(
        argv_radio, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL
    );
    if (!p1) {
        return;
    }
    wp->scan_in_flight = true;
    if (force_rescan) {
        wp->busy = true;
        wp->status_is_error = false;
        snprintf(wp->status_msg, sizeof(wp->status_msg), "Scanning nearby Wi-Fi networks...");
        rebuild_wifi_popup_ui(wp);
    }
    WifiScanPollCtx *sc = calloc(1, sizeof(*sc));
    sc->wp = wp;
    sc->force_rescan = force_rescan;
    g_subprocess_communicate_utf8_async(p1, NULL, wp->cancellable, on_scan_step1_radio_done, sc);
    g_object_unref(p1);
}

static void on_toggle_wifi_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    bool target_on = !wp->wifi_enabled;
    wp->pending_pwd_ssid[0] = '\0';
    const char *argv[] = {"nmcli", "radio", "wifi", target_on ? "on" : "off", NULL};
    run_nmcli_action_async(
        wp,
        argv,
        target_on ? "Enabling Wi-Fi radio..." : "Disabling Wi-Fi radio...",
        target_on ? "Enable Wi-Fi" : "Disable Wi-Fi"
    );
}

static void on_disconnect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (!wp->dev_sum.has_wifi_device) {
        return;
    }
    const char *argv[] = {"nmcli", "device", "disconnect", wp->dev_sum.wifi_device, NULL};
    run_nmcli_action_async(wp, argv, "Disconnecting active Wi-Fi...", "Disconnect Wi-Fi");
}

static void on_ap_row_clicked(GtkButton *btn, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "ap-idx"));
    if (idx < 0 || idx >= wp->ap_count || wp->busy) {
        return;
    }
    const MutaraWifiAp *ap = &wp->aps[idx];
    if (ap->in_use) {
        return;
    }
    if (ap->is_saved) {
        wp->pending_pwd_ssid[0] = '\0';
        char msg[192];
        snprintf(msg, sizeof(msg), "Connecting to %s...", ap->ssid);
        const char *argv[] = {"nmcli", "connection", "up", "id", ap->ssid, NULL};
        run_nmcli_action_async(wp, argv, msg, "Connect Wi-Fi");
        return;
    }
    if (!ap->secured) {
        wp->pending_pwd_ssid[0] = '\0';
        char msg[192];
        snprintf(msg, sizeof(msg), "Connecting to %s...", ap->ssid);
        const char *argv[] = {"nmcli", "device", "wifi", "connect", ap->ssid, NULL};
        run_nmcli_action_async(wp, argv, msg, "Connect open Wi-Fi");
        return;
    }
    snprintf(wp->pending_pwd_ssid, sizeof(wp->pending_pwd_ssid), "%s", ap->ssid);
    wp->status_msg[0] = '\0';
    rebuild_wifi_popup_ui(wp);
    gtk_widget_grab_focus(wp->pwd_entry);
}

static void on_pwd_connect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (wp->pending_pwd_ssid[0] == '\0' || wp->busy) {
        return;
    }
    const char *pwd = gtk_entry_get_text(GTK_ENTRY(wp->pwd_entry));
    if (!pwd || pwd[0] == '\0') {
        snprintf(wp->status_msg, sizeof(wp->status_msg), "Enter the Wi-Fi password first.");
        wp->status_is_error = true;
        rebuild_wifi_popup_ui(wp);
        return;
    }
    char msg[192];
    snprintf(msg, sizeof(msg), "Authenticating with %s...", wp->pending_pwd_ssid);
    const char *argv[] = {
        "nmcli", "device", "wifi", "connect", wp->pending_pwd_ssid, "password", pwd, NULL
    };
    run_nmcli_action_async(wp, argv, msg, "Connect secured Wi-Fi");
}

static void on_pwd_entry_activate(GtkEntry *entry, gpointer user_data) {
    (void)entry;
    on_pwd_connect_clicked(NULL, user_data);
}

static void on_pwd_cancel_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    wp->pending_pwd_ssid[0] = '\0';
    gtk_entry_set_text(GTK_ENTRY(wp->pwd_entry), "");
    rebuild_wifi_popup_ui(wp);
}

static void on_pwd_show_toggled(GtkButton *btn, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    gboolean vis = !gtk_entry_get_visibility(GTK_ENTRY(wp->pwd_entry));
    gtk_entry_set_visibility(GTK_ENTRY(wp->pwd_entry), vis);
    gtk_button_set_label(btn, vis ? "Hide" : "Show");
}

static void on_rescan_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    refresh_wifi_state_async(wp, true);
}

static void spawn_detached_tool(const char *const *argv) {
    g_spawn_async(
        NULL,
        (gchar **)argv,
        NULL,
        G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
        NULL,
        NULL,
        NULL,
        NULL
    );
}

static void on_advanced_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    mutara_wifi_popup_hide(wp);
    const char *argv[] = {"nm-connection-editor", NULL};
    spawn_detached_tool(argv);
}

static void on_monitor_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    mutara_wifi_popup_hide(wp);
    const char *argv[] = {"mutara-control-center", "--page", "network-monitor", NULL};
    spawn_detached_tool(argv);
}

static void rebuild_wifi_popup_ui(MutaraWifiPopup *wp) {
    if (!wp || !wp->win) {
        return;
    }

    /* 1. Explicit Disable Wi-Fi vs Enable Wi-Fi toggle button */
    gtk_button_set_label(
        GTK_BUTTON(wp->toggle_btn), mutara_wifi_toggle_button_label(wp->wifi_enabled)
    );
    gtk_widget_set_sensitive(wp->toggle_btn, !wp->busy);
    GtkStyleContext *tctx = gtk_widget_get_style_context(wp->toggle_btn);
    if (wp->wifi_enabled) {
        gtk_style_context_remove_class(tctx, "mutara-wifi-btn-primary");
        gtk_style_context_add_class(tctx, "mutara-wifi-btn-disable");
    } else {
        gtk_style_context_remove_class(tctx, "mutara-wifi-btn-disable");
        gtk_style_context_add_class(tctx, "mutara-wifi-btn-primary");
    }

    /* 2. Header subtitle */
    char sub[192];
    if (!wp->wifi_enabled) {
        if (wp->dev_sum.ethernet_connected) {
            snprintf(sub, sizeof(sub), "Wi-Fi disabled • Wired (%s) online", wp->dev_sum.ethernet_device);
        } else {
            snprintf(sub, sizeof(sub), "Wireless radio is currently off");
        }
    } else if (wp->dev_sum.wifi_connected) {
        if (wp->dev_sum.vpn_active) {
            snprintf(sub, sizeof(sub), "Online • VPN: %s", wp->dev_sum.vpn_name);
        } else if (wp->dev_sum.ethernet_connected) {
            snprintf(sub, sizeof(sub), "Online • Wired (%s) also active", wp->dev_sum.ethernet_device);
        } else {
            snprintf(sub, sizeof(sub), "Connected via %s", wp->dev_sum.wifi_device);
        }
    } else if (wp->dev_sum.ethernet_connected) {
        snprintf(sub, sizeof(sub), "Ethernet (%s) connected • Wi-Fi idle", wp->dev_sum.ethernet_device);
    } else {
        snprintf(sub, sizeof(sub), "Select a wireless network below");
    }
    gtk_label_set_text(GTK_LABEL(wp->sub_lbl), sub);
    gtk_widget_queue_draw(wp->hdr_icon);

    /* 3. Active network card */
    if (wp->wifi_enabled && wp->dev_sum.wifi_connected) {
        int sig = 85;
        bool sec = true;
        for (int i = 0; i < wp->ap_count; i++) {
            if (wp->aps[i].in_use || strcmp(wp->aps[i].ssid, wp->dev_sum.active_ssid) == 0) {
                sig = wp->aps[i].signal;
                sec = wp->aps[i].secured;
                break;
            }
        }
        char meta[128];
        snprintf(meta, sizeof(meta), "Active • Signal %d%% • %s", sig, sec ? "Secured" : "Open");
        gtk_label_set_text(GTK_LABEL(wp->active_ssid_lbl), wp->dev_sum.active_ssid);
        gtk_label_set_text(GTK_LABEL(wp->active_meta_lbl), meta);
        gtk_widget_set_sensitive(wp->disconnect_btn, !wp->busy);
        gtk_widget_show_all(wp->active_card);
    } else {
        gtk_widget_hide(wp->active_card);
    }

    /* 4. Status feedback banner */
    if (wp->status_msg[0] != '\0') {
        gtk_label_set_text(GTK_LABEL(wp->status_lbl), wp->status_msg);
        GtkStyleContext *sctx = gtk_widget_get_style_context(wp->status_lbl);
        gtk_style_context_remove_class(sctx, "mutara-wifi-status-info");
        gtk_style_context_remove_class(sctx, "mutara-wifi-status-err");
        gtk_style_context_add_class(
            sctx, wp->status_is_error ? "mutara-wifi-status-err" : "mutara-wifi-status-info"
        );
        gtk_widget_show(wp->status_lbl);
    } else {
        gtk_widget_hide(wp->status_lbl);
    }

    /* 5. AP list vs Off placeholder */
    GList *children = gtk_container_get_children(GTK_CONTAINER(wp->ap_list_box));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);

    if (!wp->wifi_enabled) {
        gtk_widget_hide(wp->list_scroll);
        gtk_widget_hide(wp->pwd_box);
        if (wp->dev_sum.ethernet_connected || wp->dev_sum.vpn_active) {
            gtk_label_set_text(
                GTK_LABEL(wp->off_sub_lbl),
                "Wired / VPN network remains online. Click 'Enable Wi-Fi' to turn wireless back on."
            );
        } else {
            gtk_label_set_text(
                GTK_LABEL(wp->off_sub_lbl),
                "Click 'Enable Wi-Fi' above to turn wireless networking back on."
            );
        }
        gtk_widget_show_all(wp->off_box);
    } else {
        gtk_widget_hide(wp->off_box);
        if (wp->ap_count == 0) {
            GtkWidget *empty = gtk_label_new(
                wp->busy ? "Scanning wireless channels..." : "No nearby Wi-Fi networks found."
            );
            gtk_style_context_add_class(gtk_widget_get_style_context(empty), "mutara-wifi-sub");
            gtk_widget_set_margin_top(empty, 24);
            gtk_widget_set_margin_bottom(empty, 24);
            gtk_box_pack_start(GTK_BOX(wp->ap_list_box), empty, FALSE, FALSE, 0);
        } else {
            for (int i = 0; i < wp->ap_count; i++) {
                const MutaraWifiAp *ap = &wp->aps[i];
                GtkWidget *row_btn = gtk_button_new();
                GtkStyleContext *rctx = gtk_widget_get_style_context(row_btn);
                gtk_style_context_add_class(rctx, "mutara-wifi-ap-btn");
                if (ap->in_use) {
                    gtk_style_context_add_class(rctx, "mutara-wifi-ap-active");
                }
                g_object_set_data(G_OBJECT(row_btn), "ap-idx", GINT_TO_POINTER(i));
                g_signal_connect(row_btn, "clicked", G_CALLBACK(on_ap_row_clicked), wp);

                GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
                GtkWidget *bars = gtk_drawing_area_new();
                gtk_widget_set_size_request(bars, 16, 16);
                gtk_widget_set_valign(bars, GTK_ALIGN_CENTER);
                g_signal_connect(
                    bars, "draw", G_CALLBACK(on_draw_signal_bars), GINT_TO_POINTER(ap->signal)
                );
                gtk_box_pack_start(GTK_BOX(hbox), bars, FALSE, FALSE, 0);

                GtkWidget *name_lbl = gtk_label_new(ap->ssid);
                gtk_label_set_xalign(GTK_LABEL(name_lbl), 0.0f);
                gtk_label_set_ellipsize(GTK_LABEL(name_lbl), PANGO_ELLIPSIZE_END);
                gtk_widget_set_hexpand(name_lbl, TRUE);
                gtk_box_pack_start(GTK_BOX(hbox), name_lbl, TRUE, TRUE, 0);

                if (ap->in_use) {
                    GtkWidget *pill = gtk_label_new("Connected");
                    gtk_style_context_add_class(
                        gtk_widget_get_style_context(pill), "mutara-wifi-pill-ok"
                    );
                    gtk_box_pack_start(GTK_BOX(hbox), pill, FALSE, FALSE, 0);
                } else if (ap->is_saved) {
                    GtkWidget *pill = gtk_label_new("Saved");
                    gtk_style_context_add_class(
                        gtk_widget_get_style_context(pill), "mutara-wifi-pill-saved"
                    );
                    gtk_box_pack_start(GTK_BOX(hbox), pill, FALSE, FALSE, 0);
                }

                char tag[32];
                snprintf(tag, sizeof(tag), "%s %d%%", ap->secured ? "WPA" : "Open", ap->signal);
                GtkWidget *tag_lbl = gtk_label_new(tag);
                gtk_style_context_add_class(
                    gtk_widget_get_style_context(tag_lbl), "mutara-wifi-sub"
                );
                gtk_box_pack_start(GTK_BOX(hbox), tag_lbl, FALSE, FALSE, 0);

                gtk_container_add(GTK_CONTAINER(row_btn), hbox);
                gtk_box_pack_start(GTK_BOX(wp->ap_list_box), row_btn, FALSE, FALSE, 0);
            }
        }
        gtk_widget_show_all(wp->list_scroll);

        if (wp->pending_pwd_ssid[0] != '\0') {
            char ptitle[192];
            snprintf(ptitle, sizeof(ptitle), "Password for %s", wp->pending_pwd_ssid);
            gtk_label_set_text(GTK_LABEL(wp->pwd_title_lbl), ptitle);
            gtk_widget_set_sensitive(wp->pwd_connect_btn, !wp->busy);
            gtk_widget_show_all(wp->pwd_box);
        } else {
            gtk_widget_hide(wp->pwd_box);
        }
    }

    gtk_widget_set_sensitive(wp->rescan_btn, wp->wifi_enabled && !wp->busy);
    if (gtk_widget_get_visible(wp->win)) {
        GtkRequisition min_req = {0, 0};
        GtkRequisition nat_req = {0, 0};
        gtk_widget_get_preferred_size(wp->win, &min_req, &nat_req);
        int min_total_w = WIFI_CARD_W + MUTARA_GLASS_PAD * 2;
        int total_w = nat_req.width > min_total_w ? nat_req.width : min_total_w;
        int total_h = nat_req.height > 180 ? nat_req.height : 240;
        gtk_window_resize(GTK_WINDOW(wp->win), total_w, total_h);
    }
    gtk_widget_queue_draw(wp->win);
}

static gboolean on_wifi_win_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    int aw = gtk_widget_get_allocated_width(widget);
    int ah = gtk_widget_get_allocated_height(widget);
    int card_w = aw - MUTARA_GLASS_PAD * 2;
    int card_h = ah - MUTARA_GLASS_PAD * 2;
    if (card_w < 100) {
        card_w = WIFI_CARD_W;
    }
    if (card_h < 80) {
        card_h = 200;
    }
    mutara_paint_surface_card(
        widget,
        cr,
        wp->style,
        card_w,
        card_h,
        WIFI_CARD_RADIUS,
        wp->raw_bg,
        wp->blur_bg,
        wp->wifi_enabled ? 0.80 : 0.0,
        wp->wifi_enabled
    );
    return FALSE;
}

static void on_wifi_size_allocate(GtkWidget *widget, GdkRectangle *alloc, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (alloc->width != wp->last_alloc_w || alloc->height != wp->last_alloc_h) {
        wp->last_alloc_w = alloc->width;
        wp->last_alloc_h = alloc->height;
        int cw = alloc->width - MUTARA_GLASS_PAD * 2;
        int ch = alloc->height - MUTARA_GLASS_PAD * 2;
        if (cw > 40 && ch > 40) {
            mutara_apply_rounded_window_shape(widget, cw, ch, WIFI_CARD_RADIUS);
        }
    }
}

static gboolean on_wifi_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer user_data) {
    (void)ev;
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (!wp->preview_mode) {
        gtk_widget_hide(w);
    }
    return FALSE;
}

static gboolean on_wifi_key_press(GtkWidget *w, GdkEventKey *ev, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (ev->keyval == GDK_KEY_Escape) {
        if (wp->pending_pwd_ssid[0] != '\0') {
            wp->pending_pwd_ssid[0] = '\0';
            rebuild_wifi_popup_ui(wp);
        } else {
            gtk_widget_hide(w);
        }
        return TRUE;
    }
    return FALSE;
}

static void position_and_show_wifi_popup(
    MutaraWifiPopup *wp,
    bool has_icon_rect,
    GdkRectangle icon_rect
) {
    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);

    GtkRequisition min_req = {0, 0};
    GtkRequisition nat_req = {0, 0};
    gtk_widget_get_preferred_size(wp->win, &min_req, &nat_req);
    int min_total_w = WIFI_CARD_W + MUTARA_GLASS_PAD * 2;
    int total_w = nat_req.width > min_total_w ? nat_req.width : min_total_w;
    int total_h = nat_req.height > 180 ? nat_req.height : 240;

    int wx = mon.x + mon.width - total_w - 10;
    int wy = mon.y + 34;
    if (has_icon_rect) {
        wx = icon_rect.x + icon_rect.width / 2 - total_w / 2;
        if (icon_rect.y > mon.y + mon.height / 2) {
            wy = icon_rect.y - total_h - 4;
        } else {
            wy = icon_rect.y + icon_rect.height + 4;
        }
    }
    if (wx < mon.x + 8) {
        wx = mon.x + 8;
    }
    if (wx + total_w > mon.x + mon.width - 8) {
        wx = mon.x + mon.width - total_w - 8;
    }

    if (wp->style == MUTARA_STYLE_GLASS) {
        mutara_capture_frosted_backdrop(
            gdk_display_get_default(), wx, wy, total_w, total_h, &wp->raw_bg, &wp->blur_bg
        );
    } else {
        if (wp->raw_bg) {
            cairo_surface_destroy(wp->raw_bg);
            wp->raw_bg = NULL;
        }
        if (wp->blur_bg) {
            cairo_surface_destroy(wp->blur_bg);
            wp->blur_bg = NULL;
        }
    }

    gtk_window_resize(GTK_WINDOW(wp->win), total_w, total_h);
    gtk_window_move(GTK_WINDOW(wp->win), wx, wy);
    gtk_widget_show(wp->win);
    if (gtk_widget_get_window(wp->win)) {
        gdk_window_move(gtk_widget_get_window(wp->win), wx, wy);
        gdk_window_raise(gtk_widget_get_window(wp->win));
    }
    gtk_window_present(GTK_WINDOW(wp->win));
}

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void on_wifi_tray_activate(GtkStatusIcon *icon, gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (gtk_widget_get_visible(wp->win)) {
        gtk_widget_hide(wp->win);
        return;
    }
    GdkRectangle icon_rect = {0, 0, 0, 0};
    bool has_rect = gtk_status_icon_get_geometry(icon, NULL, &icon_rect, NULL);
    rebuild_wifi_popup_ui(wp);
    position_and_show_wifi_popup(wp, has_rect, icon_rect);
    refresh_wifi_state_async(wp, false);
}
G_GNUC_END_IGNORE_DEPRECATIONS

static void start_nmcli_monitor_stream(MutaraWifiPopup *wp);

static gboolean on_nmcli_monitor_debounce(gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    wp->monitor_debounce_id = 0;
    if (!wp->busy) {
        refresh_wifi_state_async(wp, false);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_nmcli_monitor_retry(gpointer user_data) {
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    wp->monitor_retry_id = 0;
    start_nmcli_monitor_stream(wp);
    return G_SOURCE_REMOVE;
}

static void on_nmcli_monitor_line(GObject *src, GAsyncResult *res, gpointer user_data) {
    GError *err = NULL;
    gsize len = 0;
    char *line = g_data_input_stream_read_line_finish(G_DATA_INPUT_STREAM(src), res, &len, &err);
    if (err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_error_free(err);
        g_free(line);
        return;
    }
    MutaraWifiPopup *wp = (MutaraWifiPopup *)user_data;
    if (!line) {
        if (err) {
            g_error_free(err);
        }
        if (wp->monitor_stream) {
            g_object_unref(wp->monitor_stream);
            wp->monitor_stream = NULL;
        }
        if (wp->monitor_proc) {
            g_object_unref(wp->monitor_proc);
            wp->monitor_proc = NULL;
        }
        if (!wp->preview_mode && wp->monitor_retry_id == 0) {
            wp->monitor_retry_id =
                g_timeout_add_seconds(WIFI_MONITOR_RETRY_SECONDS, on_nmcli_monitor_retry, wp);
        }
        return;
    }

    if (line[0] != '\0' && wp->monitor_debounce_id == 0) {
        wp->monitor_debounce_id =
            g_timeout_add(WIFI_MONITOR_DEBOUNCE_MS, on_nmcli_monitor_debounce, wp);
    }
    g_free(line);

    if (wp->monitor_stream) {
        g_data_input_stream_read_line_async(
            wp->monitor_stream, G_PRIORITY_DEFAULT, wp->cancellable, on_nmcli_monitor_line, wp
        );
    }
}

static void start_nmcli_monitor_stream(MutaraWifiPopup *wp) {
    if (!wp || wp->preview_mode || wp->monitor_proc) {
        return;
    }
    const char *argv[] = {"nmcli", "monitor", NULL};
    GSubprocess *proc = g_subprocess_newv(
        argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL
    );
    if (!proc) {
        if (wp->monitor_retry_id == 0) {
            wp->monitor_retry_id =
                g_timeout_add_seconds(WIFI_MONITOR_RETRY_SECONDS, on_nmcli_monitor_retry, wp);
        }
        return;
    }
    GInputStream *pipe = g_subprocess_get_stdout_pipe(proc);
    if (!pipe) {
        g_subprocess_force_exit(proc);
        g_object_unref(proc);
        return;
    }
    wp->monitor_proc = proc;
    wp->monitor_stream = g_data_input_stream_new(pipe);
    g_data_input_stream_read_line_async(
        wp->monitor_stream, G_PRIORITY_DEFAULT, wp->cancellable, on_nmcli_monitor_line, wp
    );
}

MutaraWifiPopup *mutara_wifi_popup_create(void) {
    ensure_wifi_css_loaded();
    MutaraWifiPopup *wp = calloc(1, sizeof(*wp));
    if (!wp) {
        return NULL;
    }
    wp->wifi_enabled = true;
    wp->cancellable = g_cancellable_new();

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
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
    gtk_widget_add_events(win, GDK_KEY_PRESS_MASK | GDK_FOCUS_CHANGE_MASK);

    g_signal_connect(win, "draw", G_CALLBACK(on_wifi_win_draw), wp);
    g_signal_connect(win, "size-allocate", G_CALLBACK(on_wifi_size_allocate), wp);
    g_signal_connect(win, "focus-out-event", G_CALLBACK(on_wifi_focus_out), wp);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_wifi_key_press), wp);
    wp->win = win;

    int pad = MUTARA_GLASS_PAD + 14;
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_size_request(root, WIFI_CARD_W - 28, -1);
    gtk_widget_set_margin_start(root, pad);
    gtk_widget_set_margin_end(root, pad);
    gtk_widget_set_margin_top(root, pad - 2);
    gtk_widget_set_margin_bottom(root, pad - 2);
    gtk_container_add(GTK_CONTAINER(win), root);
    wp->root_box = root;

    /* Header */
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    wp->hdr_icon = gtk_drawing_area_new();
    gtk_widget_set_size_request(wp->hdr_icon, 22, 22);
    gtk_widget_set_valign(wp->hdr_icon, GTK_ALIGN_CENTER);
    g_signal_connect(wp->hdr_icon, "draw", G_CALLBACK(on_draw_hdr_wifi_icon), wp);
    gtk_box_pack_start(GTK_BOX(hdr), wp->hdr_icon, FALSE, FALSE, 0);

    GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    wp->title_lbl = gtk_label_new("Wi-Fi & Internet");
    gtk_label_set_xalign(GTK_LABEL(wp->title_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(wp->title_lbl), "mutara-wifi-title");
    wp->sub_lbl = gtk_label_new("Checking wireless status...");
    gtk_label_set_xalign(GTK_LABEL(wp->sub_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(wp->sub_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(wp->sub_lbl), "mutara-wifi-sub");
    gtk_box_pack_start(GTK_BOX(titles), wp->title_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(titles), wp->sub_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), titles, TRUE, TRUE, 0);

    wp->toggle_btn = gtk_button_new_with_label("Disable Wi-Fi");
    gtk_widget_set_valign(wp->toggle_btn, GTK_ALIGN_CENTER);
    g_signal_connect(wp->toggle_btn, "clicked", G_CALLBACK(on_toggle_wifi_clicked), wp);
    gtk_box_pack_end(GTK_BOX(hdr), wp->toggle_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), hdr, FALSE, FALSE, 0);

    /* Active connection card */
    wp->active_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->active_card), "mutara-wifi-active-card"
    );
    GtkWidget *act_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    wp->active_ssid_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(wp->active_ssid_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(wp->active_ssid_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->active_ssid_lbl), "mutara-wifi-title"
    );
    wp->active_meta_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(wp->active_meta_lbl), 0.0f);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->active_meta_lbl), "mutara-wifi-sub"
    );
    gtk_box_pack_start(GTK_BOX(act_col), wp->active_ssid_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(act_col), wp->active_meta_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp->active_card), act_col, TRUE, TRUE, 0);

    wp->disconnect_btn = gtk_button_new_with_label("Disconnect");
    gtk_widget_set_valign(wp->disconnect_btn, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->disconnect_btn), "mutara-wifi-btn"
    );
    g_signal_connect(wp->disconnect_btn, "clicked", G_CALLBACK(on_disconnect_clicked), wp);
    gtk_box_pack_end(GTK_BOX(wp->active_card), wp->disconnect_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), wp->active_card, FALSE, FALSE, 0);

    /* Status banner */
    wp->status_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(wp->status_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(wp->status_lbl), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(root), wp->status_lbl, FALSE, FALSE, 0);

    /* Scrollable AP list */
    wp->list_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->list_scroll), "mutara-wifi-scroll"
    );
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(wp->list_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC
    );
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(wp->list_scroll), 168);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(wp->list_scroll), 210);
    wp->ap_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(GTK_CONTAINER(wp->list_scroll), wp->ap_list_box);
    gtk_box_pack_start(GTK_BOX(root), wp->list_scroll, TRUE, TRUE, 0);

    /* Disabled placeholder */
    wp->off_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->off_box), "mutara-wifi-off-card"
    );
    GtkWidget *off_hdr = gtk_label_new("Wi-Fi is Turned Off");
    gtk_style_context_add_class(gtk_widget_get_style_context(off_hdr), "mutara-wifi-title");
    wp->off_sub_lbl = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(wp->off_sub_lbl), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(wp->off_sub_lbl), 38);
    gtk_widget_set_size_request(wp->off_sub_lbl, WIFI_CARD_W - 56, -1);
    gtk_label_set_justify(GTK_LABEL(wp->off_sub_lbl), GTK_JUSTIFY_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(wp->off_sub_lbl), "mutara-wifi-sub");
    gtk_box_pack_start(GTK_BOX(wp->off_box), off_hdr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp->off_box), wp->off_sub_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), wp->off_box, FALSE, FALSE, 0);

    /* Inline Password Box */
    wp->pwd_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->pwd_box), "mutara-wifi-pwd-box"
    );
    wp->pwd_title_lbl = gtk_label_new("Password");
    gtk_label_set_xalign(GTK_LABEL(wp->pwd_title_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(wp->pwd_title_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->pwd_title_lbl), "mutara-wifi-title"
    );
    gtk_box_pack_start(GTK_BOX(wp->pwd_box), wp->pwd_title_lbl, FALSE, FALSE, 0);

    GtkWidget *pwd_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    wp->pwd_entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(wp->pwd_entry), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(wp->pwd_entry), "Enter WPA2/WPA3 password");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->pwd_entry), "mutara-wifi-entry"
    );
    g_signal_connect(wp->pwd_entry, "activate", G_CALLBACK(on_pwd_entry_activate), wp);
    gtk_box_pack_start(GTK_BOX(pwd_row), wp->pwd_entry, TRUE, TRUE, 0);

    wp->pwd_show_btn = gtk_button_new_with_label("Show");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->pwd_show_btn), "mutara-wifi-btn"
    );
    g_signal_connect(wp->pwd_show_btn, "clicked", G_CALLBACK(on_pwd_show_toggled), wp);
    gtk_box_pack_end(GTK_BOX(pwd_row), wp->pwd_show_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp->pwd_box), pwd_row, FALSE, FALSE, 0);

    GtkWidget *pwd_actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    gtk_style_context_add_class(gtk_widget_get_style_context(cancel_btn), "mutara-wifi-btn");
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_pwd_cancel_clicked), wp);
    wp->pwd_connect_btn = gtk_button_new_with_label("Connect");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(wp->pwd_connect_btn), "mutara-wifi-btn-primary"
    );
    g_signal_connect(wp->pwd_connect_btn, "clicked", G_CALLBACK(on_pwd_connect_clicked), wp);
    gtk_box_pack_end(GTK_BOX(pwd_actions), wp->pwd_connect_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(pwd_actions), cancel_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp->pwd_box), pwd_actions, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), wp->pwd_box, FALSE, FALSE, 0);

    /* Footer */
    GtkWidget *sep = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "mutara-wifi-sep");
    gtk_box_pack_start(GTK_BOX(root), sep, FALSE, FALSE, 2);

    GtkWidget *foot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    wp->rescan_btn = gtk_button_new_with_label("Rescan");
    gtk_style_context_add_class(gtk_widget_get_style_context(wp->rescan_btn), "mutara-wifi-btn");
    g_signal_connect(wp->rescan_btn, "clicked", G_CALLBACK(on_rescan_clicked), wp);
    gtk_box_pack_start(GTK_BOX(foot), wp->rescan_btn, FALSE, FALSE, 0);

    GtkWidget *mon_btn = gtk_button_new_with_label("Monitor");
    gtk_style_context_add_class(gtk_widget_get_style_context(mon_btn), "mutara-wifi-btn");
    g_signal_connect(mon_btn, "clicked", G_CALLBACK(on_monitor_clicked), wp);
    gtk_box_pack_end(GTK_BOX(foot), mon_btn, FALSE, FALSE, 0);

    GtkWidget *adv_btn = gtk_button_new_with_label("Advanced");
    gtk_style_context_add_class(gtk_widget_get_style_context(adv_btn), "mutara-wifi-btn");
    g_signal_connect(adv_btn, "clicked", G_CALLBACK(on_advanced_clicked), wp);
    gtk_box_pack_end(GTK_BOX(foot), adv_btn, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(root), foot, FALSE, FALSE, 0);
    gtk_widget_show_all(root);
    rebuild_wifi_popup_ui(wp);
    return wp;
}

void mutara_wifi_popup_start_tray(MutaraWifiPopup *wp, MutaraVisualStyle initial_style) {
    if (!wp) {
        return;
    }
    wp->style = initial_style;
    GdkPixbuf *pb = render_wifi_tray_pixbuf(16, true, true, 85);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    wp->tray_icon = gtk_status_icon_new_from_pixbuf(pb);
    gtk_status_icon_set_name(wp->tray_icon, "mutara-osd-network");
    gtk_status_icon_set_visible(wp->tray_icon, TRUE);
    gtk_status_icon_set_tooltip_text(wp->tray_icon, "Wi-Fi & Internet");
    g_signal_connect(wp->tray_icon, "activate", G_CALLBACK(on_wifi_tray_activate), wp);
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_object_unref(pb);

    refresh_wifi_state_async(wp, false);
    start_nmcli_monitor_stream(wp);
}

void mutara_wifi_popup_set_style(MutaraWifiPopup *wp, MutaraVisualStyle style) {
    if (!wp) {
        return;
    }
    wp->style = style;
    if (wp->win && gtk_widget_get_visible(wp->win)) {
        gtk_widget_queue_draw(wp->win);
    }
}

void mutara_wifi_popup_hide(MutaraWifiPopup *wp) {
    if (wp && wp->win && gtk_widget_get_visible(wp->win)) {
        gtk_widget_hide(wp->win);
    }
}

void mutara_wifi_popup_populate_preview_mock(
    MutaraWifiPopup *wp,
    MutaraVisualStyle style,
    bool wifi_enabled
) {
    if (!wp) {
        return;
    }
    wp->preview_mode = true;
    wp->style = style;
    wp->wifi_enabled = wifi_enabled;
    memset(&wp->dev_sum, 0, sizeof(wp->dev_sum));
    wp->dev_sum.has_wifi_device = true;
    snprintf(wp->dev_sum.wifi_device, sizeof(wp->dev_sum.wifi_device), "wlan0");
    wp->dev_sum.vpn_active = true;
    snprintf(wp->dev_sum.vpn_name, sizeof(wp->dev_sum.vpn_name), "tailscale0");

    if (wifi_enabled) {
        wp->dev_sum.wifi_connected = true;
        snprintf(wp->dev_sum.active_ssid, sizeof(wp->dev_sum.active_ssid), "Bamboe_Range");
        wp->ap_count = 4;
        wp->aps[0] = (MutaraWifiAp){true, "Bamboe_Range", true, 88, true};
        wp->aps[1] = (MutaraWifiAp){false, "Mutara_Studio_5G", true, 76, true};
        wp->aps[2] = (MutaraWifiAp){false, "Cafe:5G_Guest", true, 63, false};
        wp->aps[3] = (MutaraWifiAp){false, "Campus_Open_WiFi", false, 48, false};
    } else {
        wp->ap_count = 0;
    }

    rebuild_wifi_popup_ui(wp);
    GdkRectangle mon;
    mutara_get_active_monitor_geometry(&mon);
    GdkRectangle fake_icon = {mon.width - 130, 0, 16, 32};
    position_and_show_wifi_popup(wp, true, fake_icon);
}

void mutara_wifi_popup_destroy(MutaraWifiPopup *wp) {
    if (!wp) {
        return;
    }
    if (wp->monitor_debounce_id != 0) {
        g_source_remove(wp->monitor_debounce_id);
        wp->monitor_debounce_id = 0;
    }
    if (wp->monitor_retry_id != 0) {
        g_source_remove(wp->monitor_retry_id);
        wp->monitor_retry_id = 0;
    }
    if (wp->cancellable) {
        g_cancellable_cancel(wp->cancellable);
        g_object_unref(wp->cancellable);
        wp->cancellable = NULL;
    }
    if (wp->monitor_stream) {
        g_object_unref(wp->monitor_stream);
        wp->monitor_stream = NULL;
    }
    if (wp->monitor_proc) {
        g_subprocess_force_exit(wp->monitor_proc);
        g_object_unref(wp->monitor_proc);
        wp->monitor_proc = NULL;
    }
    if (wp->raw_bg) {
        cairo_surface_destroy(wp->raw_bg);
        wp->raw_bg = NULL;
    }
    if (wp->blur_bg) {
        cairo_surface_destroy(wp->blur_bg);
        wp->blur_bg = NULL;
    }
    if (wp->tray_icon) {
        g_object_unref(wp->tray_icon);
        wp->tray_icon = NULL;
    }
    if (wp->win) {
        gtk_widget_destroy(wp->win);
        wp->win = NULL;
    }
    free(wp);
}

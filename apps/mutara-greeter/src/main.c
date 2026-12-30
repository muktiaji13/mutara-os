#define _POSIX_C_SOURCE 200809L
#include "auth_state.h"

#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdk.h>
#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef MUTARA_PREVIEW_ONLY
#include <lightdm.h>
#endif

typedef struct {
    GreeterAuthModel auth;
    GtkWidget *window;
    GtkWidget *card;
    GtkWidget *clock_lbl;
    GtkWidget *date_lbl;
    GtkWidget *user_combo;
    GtkWidget *pass_entry;
    GtkWidget *error_lbl;
    GtkWidget *signin_btn;
    GtkWidget *session_combo;
    GdkPixbuf *wallpaper_pb;
    bool suppress_user_signal;
    bool caps_lock_on;
    bool preview_mode;
    bool preview_error_mode;
    const char *screenshot_path;
    int exit_status;
#ifndef MUTARA_PREVIEW_ONLY
    LightDMGreeter *ldm;
#endif
} MutaraGreeterApp;

static bool resolve_design_asset_path(const char *rel_sys_path, char *out, size_t cap) {
    if (!rel_sys_path || !out || cap == 0) {
        return false;
    }
    int n = snprintf(out, cap, "/%s", rel_sys_path);
    if (n > 0 && (size_t)n < cap && access(out, R_OK) == 0) {
        return true;
    }
    const char *design_out = getenv("MUTARA_DESIGN_OUT");
    if (design_out && design_out[0] != '\0') {
        n = snprintf(out, cap, "%s/%s", design_out, rel_sys_path);
        if (n > 0 && (size_t)n < cap && access(out, R_OK) == 0) {
            return true;
        }
    }
    out[0] = '\0';
    return false;
}

static GtkWidget *load_symbolic_svg(const char *name, int px) {
    char rel_buf[256];
    char resolved[512];
    snprintf(
        rel_buf, sizeof(rel_buf), "usr/share/icons/Mutara-Icons/scalable/actions/%s.svg", name
    );
    if (resolve_design_asset_path(rel_buf, resolved, sizeof(resolved))) {
        GError *err = NULL;
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(resolved, px, px, TRUE, &err);
        if (pb) {
            GtkWidget *img = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            return img;
        }
        if (err) {
            g_error_free(err);
        }
    }
    GtkWidget *fallback = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(fallback), px);
    return fallback;
}

static gboolean update_clock_labels(gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    if (app->preview_mode) {
        gtk_label_set_text(GTK_LABEL(app->clock_lbl), "22:45");
        gtk_label_set_text(GTK_LABEL(app->date_lbl), "Wednesday, 16 December");
        return G_SOURCE_REMOVE;
    }
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char tbuf[32];
    char dbuf[64];
    strftime(tbuf, sizeof(tbuf), "%H:%M", &tm_now);
    strftime(dbuf, sizeof(dbuf), "%A, %d %B", &tm_now);
    gtk_label_set_text(GTK_LABEL(app->clock_lbl), tbuf);
    gtk_label_set_text(GTK_LABEL(app->date_lbl), dbuf);
    return G_SOURCE_CONTINUE;
}

static gboolean on_draw_wallpaper(GtkWidget *widget, cairo_t *cr, gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    int ww = gtk_widget_get_allocated_width(widget);
    int wh = gtk_widget_get_allocated_height(widget);

    /* Deep Slate #0B0F19 fallback fill */
    cairo_set_source_rgb(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0);
    cairo_paint(cr);

    if (app->wallpaper_pb && ww > 0 && wh > 0) {
        int pw = gdk_pixbuf_get_width(app->wallpaper_pb);
        int ph = gdk_pixbuf_get_height(app->wallpaper_pb);
        double sx = (double)ww / (double)pw;
        double sy = (double)wh / (double)ph;
        double scale = sx > sy ? sx : sy;
        double ox = ((double)ww - (double)pw * scale) * 0.5;
        double oy = ((double)wh - (double)ph * scale) * 0.5;
        cairo_save(cr);
        cairo_translate(cr, ox, oy);
        cairo_scale(cr, scale, scale);
        gdk_cairo_set_source_pixbuf(cr, app->wallpaper_pb, 0.0, 0.0);
        cairo_paint(cr);
        cairo_restore(cr);
    }
    return FALSE;
}

static void sync_error_ui(MutaraGreeterApp *app) {
    GtkStyleContext *ctx = gtk_widget_get_style_context(app->pass_entry);
    GtkStyleContext *ectx = gtk_widget_get_style_context(app->error_lbl);
    if (app->auth.has_error) {
        gtk_style_context_add_class(ctx, "error");
        gtk_style_context_remove_class(ectx, "mutara-caps-warning");
        gtk_label_set_text(GTK_LABEL(app->error_lbl), app->auth.error_message);
    } else {
        gtk_style_context_remove_class(ctx, "error");
        const char *caps_msg = greeter_caps_lock_warning_text(app->caps_lock_on);
        if (caps_msg[0] != '\0') {
            gtk_style_context_add_class(ectx, "mutara-caps-warning");
        } else {
            gtk_style_context_remove_class(ectx, "mutara-caps-warning");
        }
        gtk_label_set_text(GTK_LABEL(app->error_lbl), caps_msg);
    }
    if (app->auth.state == GREETER_STATE_READY_NOPASSWD) {
        gtk_entry_set_placeholder_text(GTK_ENTRY(app->pass_entry),
                                       "Live session ready - press Enter");
    } else {
        gtk_entry_set_placeholder_text(GTK_ENTRY(app->pass_entry), "Password");
    }
}

static void on_keymap_state_changed(GdkKeymap *km, gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    bool next_caps = km ? (gdk_keymap_get_caps_lock_state(km) != FALSE) : false;
    if (next_caps != app->caps_lock_on) {
        app->caps_lock_on = next_caps;
        sync_error_ui(app);
    }
}

static void execute_greeter_action(MutaraGreeterApp *app, GreeterAction act) {
    sync_error_ui(app);
#ifndef MUTARA_PREVIEW_ONLY
    if (!app->preview_mode && app->ldm) {
        GError *err = NULL;
        if (act == GREETER_ACTION_START_AUTH || act == GREETER_ACTION_RESTART_AUTH) {
            if (lightdm_greeter_get_in_authentication(app->ldm)) {
                lightdm_greeter_cancel_authentication(app->ldm, NULL);
            }
            if (!lightdm_greeter_authenticate(app->ldm, app->auth.selected_user, &err)) {
                if (err) {
                    g_warning("LightDM authenticate error: %s", err->message);
                    g_error_free(err);
                }
            }
        } else if (act == GREETER_ACTION_RESPOND_SECRET) {
            if (!lightdm_greeter_respond(app->ldm, app->auth.pending_secret, &err)) {
                if (err) {
                    g_warning("LightDM respond error: %s", err->message);
                    g_error_free(err);
                }
            }
        } else if (act == GREETER_ACTION_START_SESSION) {
            const char *sess = gtk_combo_box_get_active_id(GTK_COMBO_BOX(app->session_combo));
            if (!sess || sess[0] == '\0') {
                sess = "xfce";
            }
            if (!lightdm_greeter_start_session_sync(app->ldm, sess, &err)) {
                app->auth.has_error = true;
                snprintf(app->auth.error_message, sizeof(app->auth.error_message),
                         "Failed to start desktop session (%s).", sess);
                if (err) {
                    g_error_free(err);
                }
                sync_error_ui(app);
            }
        }
    }
#else
    (void)act;
#endif
}

static void on_user_changed(GtkComboBox *combo, gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    if (app->suppress_user_signal) {
        return;
    }
    const char *uid = gtk_combo_box_get_active_id(combo);
    gtk_entry_set_text(GTK_ENTRY(app->pass_entry), "");
    GreeterAction act = greeter_auth_select_user(&app->auth, uid ? uid : "");
    execute_greeter_action(app, act);
}

static void on_submit_clicked(GtkWidget *w, gpointer data) {
    (void)w;
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    const char *pw = gtk_entry_get_text(GTK_ENTRY(app->pass_entry));
    GreeterAction act = greeter_auth_submit(&app->auth, pw);
    execute_greeter_action(app, act);
}

static void on_toggle_password_eye(GtkEntry *entry, GtkEntryIconPosition pos, GdkEvent *ev, gpointer data) {
    (void)ev;
    (void)data;
    if (pos == GTK_ENTRY_ICON_SECONDARY) {
        gboolean next_vis = !gtk_entry_get_visibility(entry);
        gtk_entry_set_visibility(entry, next_vis);
        gtk_entry_set_icon_from_icon_name(
            entry,
            GTK_ENTRY_ICON_SECONDARY,
            next_vis ? "view-conceal-symbolic" : "view-reveal-symbolic");
    }
}

#ifndef MUTARA_PREVIEW_ONLY
static void on_ldm_show_prompt(LightDMGreeter *ldm, const gchar *text, LightDMPromptType type, gpointer data) {
    (void)ldm;
    (void)text;
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    greeter_auth_on_prompt(&app->auth, type == LIGHTDM_PROMPT_TYPE_SECRET);
    if (app->auth.user_submitted && app->auth.pending_secret[0] != '\0') {
        execute_greeter_action(app, GREETER_ACTION_RESPOND_SECRET);
    } else {
        sync_error_ui(app);
    }
}

static void on_ldm_auth_complete(LightDMGreeter *ldm, gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    bool ok = lightdm_greeter_get_is_authenticated(ldm) != FALSE;
    if (!ok) {
        gtk_entry_set_text(GTK_ENTRY(app->pass_entry), "");
        gtk_widget_grab_focus(app->pass_entry);
    }
    GreeterAction act = greeter_auth_on_complete(&app->auth, ok);
    execute_greeter_action(app, act);
}
#endif

typedef struct {
    const char *action_kind;
    GtkWidget *popover;
} PowerConfirmCtx;

static void on_power_confirm_exec(GtkButton *btn, gpointer data) {
    (void)btn;
    PowerConfirmCtx *ctx = (PowerConfirmCtx *)data;
    gtk_popover_popdown(GTK_POPOVER(ctx->popover));
#ifndef MUTARA_PREVIEW_ONLY
    if (strcmp(ctx->action_kind, "shutdown") == 0) {
        lightdm_shutdown(NULL);
    } else if (strcmp(ctx->action_kind, "reboot") == 0) {
        lightdm_restart(NULL);
    } else if (strcmp(ctx->action_kind, "suspend") == 0) {
        lightdm_suspend(NULL);
    }
#endif
}

static GtkWidget *build_power_button(const char *svg_name, const char *tooltip, const char *confirm_label,
                                     const char *kind) {
    GtkWidget *btn = gtk_menu_button_new();
    GtkStyleContext *bctx = gtk_widget_get_style_context(btn);
    gtk_style_context_add_class(bctx, "compact");
    gtk_style_context_add_class(bctx, "icon-only");
    gtk_widget_set_tooltip_text(btn, tooltip);
    gtk_container_add(GTK_CONTAINER(btn), load_symbolic_svg(svg_name, 16));

    GtkWidget *pop = gtk_popover_new(btn);
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(vbox, 8);
    gtk_widget_set_margin_bottom(vbox, 8);
    gtk_widget_set_margin_start(vbox, 8);
    gtk_widget_set_margin_end(vbox, 8);

    GtkWidget *lbl = gtk_label_new(tooltip);
    GtkWidget *confirm_btn = gtk_button_new_with_label(confirm_label);
    gtk_style_context_add_class(gtk_widget_get_style_context(confirm_btn), "destructive-action");

    PowerConfirmCtx *pctx = g_new0(PowerConfirmCtx, 1);
    pctx->action_kind = kind;
    pctx->popover = pop;
    g_signal_connect(confirm_btn, "clicked", G_CALLBACK(on_power_confirm_exec), pctx);

    gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), confirm_btn, FALSE, FALSE, 0);
    gtk_widget_show_all(vbox);
    gtk_container_add(GTK_CONTAINER(pop), vbox);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn), pop);
    return btn;
}

static gboolean capture_preview_and_quit(gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    int card_w = gtk_widget_get_allocated_width(app->card);
    int pass_h = gtk_widget_get_allocated_height(app->pass_entry);
    int btn_h = gtk_widget_get_allocated_height(app->signin_btn);

    if (card_w < 376 || card_w > 450 || pass_h != 36 || btn_h != 36) {
        fprintf(stderr, "GREETER_QA_FAIL: card_w=%d pass_h=%d btn_h=%d (expected ~380..444, 36, 36)\n",
                card_w, pass_h, btn_h);
        app->exit_status = 1;
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }

    if (app->screenshot_path) {
        GdkWindow *gwin = gtk_widget_get_window(app->window);
        int w = gtk_widget_get_allocated_width(app->window);
        int h = gtk_widget_get_allocated_height(app->window);
        GdkPixbuf *pb = gdk_pixbuf_get_from_window(gwin, 0, 0, w, h);
        if (!pb || !gdk_pixbuf_save(pb, app->screenshot_path, "png", NULL, NULL)) {
            fprintf(stderr, "GREETER_QA_FAIL: failed to save screenshot %s\n", app->screenshot_path);
            app->exit_status = 1;
        } else {
            printf("GREETER_QA_OK: %s (%dx%d, card_w=%d, pass_h=%d, btn_h=%d)\n",
                   app->screenshot_path, w, h, card_w, pass_h, btn_h);
        }
        if (pb) {
            g_object_unref(pb);
        }
    }
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}

static gboolean ensure_raw_x11_focus(gpointer data) {
    MutaraGreeterApp *app = (MutaraGreeterApp *)data;
    if (!app->preview_mode && app->window) {
        GdkDisplay *disp = gdk_display_get_default();
        if (disp && gdk_display_get_n_monitors(disp) > 0) {
            GdkMonitor *mon = gdk_display_get_primary_monitor(disp);
            if (!mon) {
                mon = gdk_display_get_monitor(disp, 0);
            }
            if (mon) {
                GdkRectangle geom;
                gdk_monitor_get_geometry(mon, &geom);
                gtk_window_move(GTK_WINDOW(app->window), geom.x, geom.y);
                gtk_window_resize(GTK_WINDOW(app->window), geom.width, geom.height);
            }
        }
        GdkWindow *gw = gtk_widget_get_window(app->window);
        if (gw) {
            gdk_window_show(gw);
            gdk_window_focus(gw, GDK_CURRENT_TIME);
        }
        gtk_window_present(GTK_WINDOW(app->window));
        if (app->pass_entry) {
            gtk_widget_grab_focus(app->pass_entry);
        }
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_window_map_event(GtkWidget *widget, GdkEventAny *event, gpointer data) {
    (void)widget;
    (void)event;
    ensure_raw_x11_focus(data);
    g_timeout_add(150, ensure_raw_x11_focus, data);
    return FALSE;
}

static void load_mutara_greeter_styles(void) {
    GtkSettings *settings = gtk_settings_get_default();
    if (settings) {
        g_object_set(settings,
                     "gtk-theme-name", "Mutara-Dark",
                     "gtk-icon-theme-name", "Mutara-Icons",
                     "gtk-font-name", "Inter 10",
                     "gtk-application-prefer-dark-theme", TRUE,
                     NULL);
    }
    char css_path[512];
    GdkScreen *screen = gdk_screen_get_default();
    if (resolve_design_asset_path(
            "usr/share/themes/Mutara-Dark/gtk-3.0/gtk.css", css_path, sizeof(css_path)
        ) &&
        screen) {
        GtkCssProvider *base_p = gtk_css_provider_new();
        gtk_css_provider_load_from_path(base_p, css_path, NULL);
        gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(base_p),
                                                  GTK_STYLE_PROVIDER_PRIORITY_USER);
        g_object_unref(base_p);
    }
    if (screen) {
        const char *extra_css =
            ".mutara-greeter-clock { font-size: 48px; font-weight: 600; color: @fg_primary; }\n"
            ".mutara-greeter-date { font-size: 14px; font-weight: 400; color: @fg_secondary; }\n"
            ".mutara-greeter-avatar { background-color: @bg_elevated; border: 1px solid @border_control; "
            "border-radius: 99px; min-width: 56px; min-height: 56px; }\n"
            ".mutara-session-combo button.combo { min-height: 30px; padding: 0 10px; }\n"
            ".mutara-caps-warning { color: #F59E0B; font-size: 12px; font-weight: 600; }\n";
        GtkCssProvider *ext_p = gtk_css_provider_new();
        gtk_css_provider_load_from_data(ext_p, extra_css, -1, NULL);
        gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(ext_p),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(ext_p);
    }
}

int main(int argc, char **argv) {
    MutaraGreeterApp app;
    memset(&app, 0, sizeof(app));
    greeter_auth_init(&app.auth);

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--preview") == 0) {
            app.preview_mode = true;
            if (i + 1 < argc) {
                app.screenshot_path = argv[++i];
            }
        } else if (strcmp(argv[i], "--preview-error") == 0) {
            app.preview_mode = true;
            app.preview_error_mode = true;
            if (i + 1 < argc) {
                app.screenshot_path = argv[++i];
            }
        }
    }

    gtk_init(&argc, &argv);
    load_mutara_greeter_styles();

    char wp_path[512];
    if (resolve_design_asset_path(
            "usr/share/backgrounds/mutara/mutara-slate-1080p.png", wp_path, sizeof(wp_path)
        )) {
        app.wallpaper_pb = gdk_pixbuf_new_from_file(wp_path, NULL);
    }

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "MutaraOS Login");
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);
    gtk_widget_set_app_paintable(app.window, TRUE);

    int screen_w = 1366;
    int screen_h = 768;
    GdkDisplay *disp = gdk_display_get_default();
    if (disp && !app.preview_mode) {
        GdkMonitor *mon = gdk_display_get_primary_monitor(disp);
        if (!mon && gdk_display_get_n_monitors(disp) > 0) {
            mon = gdk_display_get_monitor(disp, 0);
        }
        if (mon) {
            GdkRectangle geom;
            gdk_monitor_get_geometry(mon, &geom);
            screen_w = geom.width;
            screen_h = geom.height;
            gtk_window_move(GTK_WINDOW(app.window), geom.x, geom.y);
        }
    }
    gtk_window_set_default_size(GTK_WINDOW(app.window), screen_w, screen_h);
    gtk_widget_set_size_request(app.window, screen_w, screen_h);
    g_signal_connect(app.window, "draw", G_CALLBACK(on_draw_wallpaper), &app);
    g_signal_connect(app.window, "map-event", G_CALLBACK(on_window_map_event), &app);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(app.window), outer);

    /* Top Clock & Date Block (48px / 14px) */
    GtkWidget *clock_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_halign(clock_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(clock_box, 56);
    app.clock_lbl = gtk_label_new("22:45");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.clock_lbl), "mutara-greeter-clock");
    app.date_lbl = gtk_label_new("Wednesday, 16 December");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.date_lbl), "mutara-greeter-date");
    gtk_box_pack_start(GTK_BOX(clock_box), app.clock_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(clock_box), app.date_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), clock_box, FALSE, FALSE, 0);

    /* Centered 380px Soft Navy Glass-Accent Card */
    GtkWidget *center_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(center_wrap, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(center_wrap, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(outer), center_wrap, TRUE, TRUE, 0);

    app.card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.card), "mutara-greeter-card");
    gtk_widget_set_size_request(app.card, 380, -1);
    gtk_box_pack_start(GTK_BOX(center_wrap), app.card, FALSE, FALSE, 0);

    /* 56px Monochrome SVG User Avatar + Branded Heading */
    GtkWidget *avatar_frame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_halign(avatar_frame, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(avatar_frame), "mutara-greeter-avatar");
    GtkWidget *avatar_img = load_symbolic_svg("avatar-default-symbolic", 24);
    gtk_widget_set_halign(avatar_img, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(avatar_img, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(avatar_frame), avatar_img, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(app.card), avatar_frame, FALSE, FALSE, 0);

    GtkWidget *heading = gtk_label_new("MutaraOS");
    gtk_style_context_add_class(gtk_widget_get_style_context(heading), "mutara-section-title");
    gtk_widget_set_halign(heading, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_bottom(heading, 4);
    gtk_box_pack_start(GTK_BOX(app.card), heading, FALSE, FALSE, 0);

    /* User Selector (36px) */
    app.user_combo = gtk_combo_box_text_new();
    gtk_box_pack_start(GTK_BOX(app.card), app.user_combo, FALSE, FALSE, 0);

    /* Password Input (36px) with SVG Visibility Toggle */
    app.pass_entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(app.pass_entry), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.pass_entry), "Password");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(app.pass_entry), GTK_ENTRY_ICON_SECONDARY,
                                      "view-reveal-symbolic");
    g_signal_connect(app.pass_entry, "icon-press", G_CALLBACK(on_toggle_password_eye), &app);
    g_signal_connect(app.pass_entry, "activate", G_CALLBACK(on_submit_clicked), &app);
    gtk_box_pack_start(GTK_BOX(app.card), app.pass_entry, FALSE, FALSE, 0);

    /* Fixed 18px Error Slot (prevents card layout jump on validation error) */
    app.error_lbl = gtk_label_new("");
    gtk_widget_set_halign(app.error_lbl, GTK_ALIGN_START);
    gtk_widget_set_size_request(app.error_lbl, -1, 18);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.error_lbl), "mutara-error-label");
    gtk_box_pack_start(GTK_BOX(app.card), app.error_lbl, FALSE, FALSE, 0);

    /* Primary 36px Sign In Button */
    app.signin_btn = gtk_button_new_with_label("Sign In");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.signin_btn), "suggested-action");
    g_signal_connect(app.signin_btn, "clicked", G_CALLBACK(on_submit_clicked), &app);
    gtk_box_pack_start(GTK_BOX(app.card), app.signin_btn, FALSE, FALSE, 0);

    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_top(sep, 4);
    gtk_widget_set_margin_bottom(sep, 4);
    gtk_box_pack_start(GTK_BOX(app.card), sep, FALSE, FALSE, 0);

    /* Bottom Action Bar: Session Selector + 32x32 Power / Reboot / Suspend SVG Buttons */
    GtkWidget *bottom_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.session_combo = gtk_combo_box_text_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(app.session_combo), "mutara-session-combo");
    gtk_box_pack_start(GTK_BOX(bottom_bar), app.session_combo, TRUE, TRUE, 0);

    GtkWidget *btn_suspend = build_power_button("system-suspend-symbolic", "Suspend System", "Suspend", "suspend");
    GtkWidget *btn_reboot = build_power_button("system-reboot-symbolic", "Restart System", "Restart", "reboot");
    GtkWidget *btn_power = build_power_button("system-shutdown-symbolic", "Power Off System", "Power Off", "shutdown");
    gtk_box_pack_end(GTK_BOX(bottom_bar), btn_power, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(bottom_bar), btn_reboot, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(bottom_bar), btn_suspend, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.card), bottom_bar, FALSE, FALSE, 0);

    g_signal_connect(app.user_combo, "changed", G_CALLBACK(on_user_changed), &app);

#ifndef MUTARA_PREVIEW_ONLY
    if (!app.preview_mode) {
        app.ldm = lightdm_greeter_new();
        g_signal_connect(app.ldm, "show-prompt", G_CALLBACK(on_ldm_show_prompt), &app);
        g_signal_connect(app.ldm, "authentication-complete", G_CALLBACK(on_ldm_auth_complete), &app);
        GError *cerr = NULL;
        if (!lightdm_greeter_connect_to_daemon_sync(app.ldm, &cerr)) {
            g_warning("Failed to connect to LightDM daemon: %s", cerr ? cerr->message : "unknown");
            if (cerr) {
                g_error_free(cerr);
            }
        }

        app.suppress_user_signal = true;
        const GList *sessions = lightdm_get_sessions();
        int s_count = 0;
        for (const GList *it = sessions; it; it = it->next) {
            LightDMSession *s = LIGHTDM_SESSION(it->data);
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.session_combo),
                                      lightdm_session_get_key(s),
                                      lightdm_session_get_name(s));
            s_count++;
        }
        if (s_count == 0) {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.session_combo), "xfce", "XFCE Desktop");
        }
        if (!gtk_combo_box_set_active_id(GTK_COMBO_BOX(app.session_combo), "xfce")) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(app.session_combo), 0);
        }

        LightDMUserList *ulist = lightdm_user_list_get_instance();
        const GList *users = lightdm_user_list_get_users(ulist);
        const char *first_uid = NULL;
        for (const GList *it = users; it; it = it->next) {
            LightDMUser *u = LIGHTDM_USER(it->data);
            const char *uname = lightdm_user_get_name(u);
            const char *dname = lightdm_user_get_display_name(u);
            char label_buf[256];
            if (dname && dname[0] != '\0' && strcmp(dname, uname) != 0) {
                snprintf(label_buf, sizeof(label_buf), "%s (%s)", dname, uname);
            } else {
                snprintf(label_buf, sizeof(label_buf), "%s", uname);
            }
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.user_combo), uname, label_buf);
            if (!first_uid) {
                first_uid = uname;
            }
        }
        if (!first_uid) {
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.user_combo), "mutara", "Mutara Live User (mutara)");
            first_uid = "mutara";
        }
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(app.user_combo), first_uid);
        app.suppress_user_signal = false;

        GreeterAction init_act = greeter_auth_select_user(&app.auth, first_uid);
        execute_greeter_action(&app, init_act);
    }
#endif

    if (app.preview_mode) {
        app.suppress_user_signal = true;
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.user_combo), "mutara", "Mutara Developer (mutara)");
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.user_combo), "mukti", "Mukti (mukti)");
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(app.user_combo), "mutara");
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(app.session_combo), "xfce", "XFCE Desktop");
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(app.session_combo), "xfce");
        app.suppress_user_signal = false;

        greeter_auth_select_user(&app.auth, "mutara");
        greeter_auth_on_prompt(&app.auth, true);
        if (app.preview_error_mode) {
            gtk_entry_set_text(GTK_ENTRY(app.pass_entry), "wrongpw");
            greeter_auth_submit(&app.auth, "wrongpw");
            gtk_entry_set_text(GTK_ENTRY(app.pass_entry), "");
            greeter_auth_on_complete(&app.auth, false);
        }
        sync_error_ui(&app);
    }

    if (disp && !app.preview_mode) {
        GdkKeymap *km = gdk_keymap_get_for_display(disp);
        if (km) {
            app.caps_lock_on = gdk_keymap_get_caps_lock_state(km) != FALSE;
            sync_error_ui(&app);
            g_signal_connect(km, "state-changed", G_CALLBACK(on_keymap_state_changed), &app);
        }
    }

    update_clock_labels(&app);
    if (!app.preview_mode) {
        g_timeout_add_seconds(15, update_clock_labels, &app);
    }

    gtk_widget_show_all(app.window);
    gtk_widget_grab_focus(app.pass_entry);

    if (app.preview_mode) {
        g_timeout_add(350, capture_preview_and_quit, &app);
    }

    gtk_main();

    if (app.wallpaper_pb) {
        g_object_unref(app.wallpaper_pb);
    }
    return app.exit_status;
}

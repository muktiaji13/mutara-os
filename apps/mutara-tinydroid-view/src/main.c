// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
// Native C11 + GTK3 + Cairo X11 Window Client for TinyDroid (--serve WebSocket).

#define _POSIX_C_SOURCE 200809L

#include "protocol.h"
#include "ws_client.h"

#include <cairo.h>
#include <dlfcn.h>
#include <errno.h>
#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

// Minimal PulseAudio pa_simple dynamic ABI (zero libpulse-dev build dependency)
typedef struct pa_simple pa_simple;
typedef struct {
    int format; // PA_SAMPLE_S16LE = 3
    uint32_t rate;
    uint8_t channels;
} td_pa_sample_spec_t;

typedef pa_simple *(*fn_pa_simple_new_t)(
    const char *server,
    const char *name,
    int dir, // PA_STREAM_PLAYBACK = 1
    const char *dev,
    const char *stream_name,
    const td_pa_sample_spec_t *ss,
    const void *map,
    const void *attr,
    int *error
);
typedef int (*fn_pa_simple_write_t)(pa_simple *s, const void *data, size_t bytes, int *error);
typedef void (*fn_pa_simple_free_t)(pa_simple *s);

typedef struct {
    void *dl_handle;
    fn_pa_simple_new_t pa_new;
    fn_pa_simple_write_t pa_write;
    fn_pa_simple_free_t pa_free;
    pa_simple *stream;
} td_audio_out_t;

static void td_audio_init(td_audio_out_t *a) {
    memset(a, 0, sizeof(*a));
    a->dl_handle = dlopen("libpulse-simple.so.0", RTLD_LAZY);
    if (!a->dl_handle) return;
    a->pa_new = (fn_pa_simple_new_t)dlsym(a->dl_handle, "pa_simple_new");
    a->pa_write = (fn_pa_simple_write_t)dlsym(a->dl_handle, "pa_simple_write");
    a->pa_free = (fn_pa_simple_free_t)dlsym(a->dl_handle, "pa_simple_free");
    if (!a->pa_new || !a->pa_write || !a->pa_free) return;
    td_pa_sample_spec_t ss = { .format = 3, .rate = 48000, .channels = 2 };
    int err = 0;
    a->stream = a->pa_new(NULL, "Mutara TinyDroid", 1, NULL, "Android Audio", &ss, NULL, NULL, &err);
}

static void td_audio_write_pcm16(td_audio_out_t *a, const uint8_t *pcm, size_t bytes) {
    if (!a || !a->stream || !a->pa_write || bytes == 0) return;
    int err = 0;
    (void)a->pa_write(a->stream, pcm, bytes, &err);
}

static void td_audio_close(td_audio_out_t *a) {
    if (!a) return;
    if (a->stream && a->pa_free) {
        a->pa_free(a->stream);
        a->stream = NULL;
    }
    if (a->dl_handle) {
        dlclose(a->dl_handle);
        a->dl_handle = NULL;
    }
}

typedef struct {
    uint16_t port;
    pid_t child_pid;
    int running;
    int ws_fd;
    int pointer_down;
    int is_fullscreen;
    int redraw_queued;
    int aspect_resized;

    GMutex fb_lock;
    GMutex ws_write_lock;
    GMutex upload_lock;
    GCond upload_cond;
    int upload_more_ack;
    int upload_active;

    td_framebuffer_t fb;
    td_audio_out_t audio;
    char status_text[160];

    GtkWidget *window;
    GtkWidget *canvas;
    GtkWidget *status_lbl;
    GtkWidget *fs_btn;
    GtkFileChooserNative *apk_chooser;
    GThread *ws_thread;
    GThread *upload_thread;
} td_app_t;

static void td_send_cmd(td_app_t *app, const char *cmd) {
    g_mutex_lock(&app->ws_write_lock);
    if (app->ws_fd >= 0) {
        (void)td_ws_send_text(app->ws_fd, cmd);
    }
    g_mutex_unlock(&app->ws_write_lock);
}

static void td_send_key_tap(td_app_t *app, int android_key, int shift) {
    char buf[64];
    snprintf(buf, sizeof(buf), "k 0 %d %d", android_key, shift);
    td_send_cmd(app, buf);
    snprintf(buf, sizeof(buf), "k 1 %d %d", android_key, shift);
    td_send_cmd(app, buf);
}

static gboolean on_idle_ui_sync(gpointer data) {
    td_app_t *app = (td_app_t *)data;
    int fb_w = 0, fb_h = 0, do_resize = 0;
    char status_copy[160];

    g_mutex_lock(&app->fb_lock);
    app->redraw_queued = 0;
    fb_w = app->fb.width;
    fb_h = app->fb.height;
    if (!app->aspect_resized && fb_w > 0 && fb_h > 0) {
        app->aspect_resized = 1;
        do_resize = 1;
    }
    snprintf(status_copy, sizeof(status_copy), "%s", app->status_text);
    g_mutex_unlock(&app->fb_lock);

    if (app->status_lbl && GTK_IS_LABEL(app->status_lbl)) {
        gtk_label_set_text(GTK_LABEL(app->status_lbl), status_copy);
    }
    if (do_resize && app->window && !app->is_fullscreen) {
        if (fb_w > fb_h) {
            gtk_window_resize(GTK_WINDOW(app->window), 920, 580);
        } else {
            gtk_window_resize(GTK_WINDOW(app->window), 420, 740);
        }
    }
    if (app->canvas && GTK_IS_WIDGET(app->canvas)) {
        gtk_widget_queue_draw(app->canvas);
    }
    return G_SOURCE_REMOVE;
}

static void queue_ui_sync(td_app_t *app) {
    int need_schedule = 0;
    g_mutex_lock(&app->fb_lock);
    if (!app->redraw_queued && app->running) {
        app->redraw_queued = 1;
        need_schedule = 1;
    }
    g_mutex_unlock(&app->fb_lock);
    if (need_schedule) {
        g_idle_add(on_idle_ui_sync, app);
    }
}

typedef struct {
    td_app_t *app;
    char *filepath;
} td_upload_job_t;

static void finish_upload_flag(td_app_t *app) {
    g_mutex_lock(&app->upload_lock);
    app->upload_active = 0;
    g_mutex_unlock(&app->upload_lock);
}

static gpointer upload_file_worker(gpointer data) {
    td_upload_job_t *job = (td_upload_job_t *)data;
    td_app_t *app = job->app;
    FILE *fp = fopen(job->filepath, "rb");
    if (!fp) {
        finish_upload_flag(app);
        g_free(job->filepath);
        g_free(job);
        return NULL;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        finish_upload_flag(app);
        g_free(job->filepath);
        g_free(job);
        return NULL;
    }
    long fsize = ftell(fp);
    rewind(fp);
    if (fsize <= 0) {
        fclose(fp);
        finish_upload_flag(app);
        g_free(job->filepath);
        g_free(job);
        return NULL;
    }

    const char *base = strrchr(job->filepath, '/');
    base = base ? (base + 1) : job->filepath;

    g_mutex_lock(&app->fb_lock);
    snprintf(app->status_text, sizeof(app->status_text), "Installing %s...", base);
    g_mutex_unlock(&app->fb_lock);
    queue_ui_sync(app);

    char hdr[512];
    snprintf(hdr, sizeof(hdr), "file %ld %s", fsize, base);

    g_mutex_lock(&app->upload_lock);
    app->upload_more_ack = 0;
    g_mutex_unlock(&app->upload_lock);
    td_send_cmd(app, hdr);

    uint8_t chunk[32768];
    size_t nread = 0;
    int all_chunks_ok = 1;
    while (app->running && (nread = fread(chunk, 1, sizeof(chunk), fp)) > 0) {
        g_mutex_lock(&app->ws_write_lock);
        int rc = app->ws_fd >= 0 ? td_ws_send_binary(app->ws_fd, chunk, nread) : -1;
        g_mutex_unlock(&app->ws_write_lock);
        if (rc < 0) {
            all_chunks_ok = 0;
            break;
        }

        int got_ack = 0;
        g_mutex_lock(&app->upload_lock);
        gint64 deadline = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
        while (app->running && !app->upload_more_ack) {
            if (!g_cond_wait_until(&app->upload_cond, &app->upload_lock, deadline)) {
                break;
            }
        }
        got_ack = app->upload_more_ack;
        app->upload_more_ack = 0;
        g_mutex_unlock(&app->upload_lock);
        if (!got_ack || !app->running) {
            all_chunks_ok = 0;
            break;
        }
    }
    if (ferror(fp) || !app->running) {
        all_chunks_ok = 0;
    }

    fclose(fp);

    if (all_chunks_ok && app->running) {
        td_send_cmd(app, "done");
        g_mutex_lock(&app->fb_lock);
        snprintf(app->status_text, sizeof(app->status_text), "Loaded %s", base);
        g_mutex_unlock(&app->fb_lock);
        queue_ui_sync(app);
    } else if (app->running) {
        g_mutex_lock(&app->fb_lock);
        snprintf(app->status_text, sizeof(app->status_text), "Transfer interrupted");
        g_mutex_unlock(&app->fb_lock);
        queue_ui_sync(app);
    }

    finish_upload_flag(app);
    g_free(job->filepath);
    g_free(job);
    return NULL;
}

static void start_async_file_drop(td_app_t *app, const char *filepath) {
    if (!filepath || !*filepath || !app->running) return;
    GThread *stale_thread = NULL;
    g_mutex_lock(&app->upload_lock);
    if (app->upload_active) {
        g_mutex_unlock(&app->upload_lock);
        g_mutex_lock(&app->fb_lock);
        snprintf(app->status_text, sizeof(app->status_text), "Install already in progress...");
        g_mutex_unlock(&app->fb_lock);
        queue_ui_sync(app);
        return;
    }
    stale_thread = app->upload_thread;
    app->upload_thread = NULL;
    app->upload_active = 1;
    g_mutex_unlock(&app->upload_lock);

    if (stale_thread) {
        g_thread_join(stale_thread);
    }

    td_upload_job_t *job = g_new0(td_upload_job_t, 1);
    job->app = app;
    job->filepath = g_strdup(filepath);
    GThread *th = g_thread_new("td-upload", upload_file_worker, job);
    g_mutex_lock(&app->upload_lock);
    app->upload_thread = th;
    g_mutex_unlock(&app->upload_lock);
}

static gboolean on_child_exited_idle(gpointer data) {
    td_app_t *app = (td_app_t *)data;
    if (app->window && GTK_IS_WIDGET(app->window)) {
        gtk_widget_destroy(app->window);
    } else {
        gtk_main_quit();
    }
    return G_SOURCE_REMOVE;
}

static gpointer ws_reader_thread(gpointer data) {
    td_app_t *app = (td_app_t *)data;
    while (app->running) {
        if (app->child_pid > 1) {
            pid_t wrc = waitpid(app->child_pid, NULL, WNOHANG);
            if (wrc == app->child_pid || (wrc < 0 && errno == ECHILD)) {
                app->child_pid = 0;
                app->running = 0;
                g_idle_add(on_child_exited_idle, app);
                break;
            }
        }
        int fd = td_ws_connect_localhost(app->port);
        if (fd < 0) {
            g_usleep(120000);
            continue;
        }

        g_mutex_lock(&app->ws_write_lock);
        app->ws_fd = fd;
        g_mutex_unlock(&app->ws_write_lock);

        g_mutex_lock(&app->fb_lock);
        snprintf(app->status_text, sizeof(app->status_text), "TinyDroid Ready");
        g_mutex_unlock(&app->fb_lock);
        queue_ui_sync(app);

        if (app->audio.stream) {
            td_send_cmd(app, "sound");
        }

        while (app->running) {
            uint8_t opcode = 0;
            uint8_t *payload = NULL;
            size_t plen = 0;
            if (td_ws_read_frame(fd, &opcode, &payload, &plen) < 0) {
                break;
            }

            if (opcode == 0x09) {
                g_mutex_lock(&app->ws_write_lock);
                if (app->ws_fd >= 0) {
                    (void)td_ws_send_pong(app->ws_fd, payload, plen);
                }
                g_mutex_unlock(&app->ws_write_lock);
            } else if (opcode == 0x01 && payload) {
                const char *txt = (const char *)payload;
                if (strncmp(txt, "mem ", 4) == 0) {
                    g_mutex_lock(&app->fb_lock);
                    snprintf(app->status_text, sizeof(app->status_text), "RAM: %s", txt + 4);
                    g_mutex_unlock(&app->fb_lock);
                    queue_ui_sync(app);
                } else if (strcmp(txt, "more") == 0) {
                    g_mutex_lock(&app->upload_lock);
                    app->upload_more_ack = 1;
                    g_cond_broadcast(&app->upload_cond);
                    g_mutex_unlock(&app->upload_lock);
                }
            } else if (opcode == 0x02 && payload) {
                if (plen >= 4 && payload[0] == 0 && payload[1] == 0) {
                    td_audio_write_pcm16(&app->audio, payload + 4, plen - 4);
                } else {
                    int prev_w = 0, prev_h = 0;
                    g_mutex_lock(&app->fb_lock);
                    prev_w = app->fb.width;
                    prev_h = app->fb.height;
                    td_rect_t dirty = {0};
                    int rc = td_decode_rle_frame(payload, plen, &app->fb, &dirty);
                    if (rc == TD_FRAME_VIDEO && (app->fb.width != prev_w || app->fb.height != prev_h)) {
                        app->aspect_resized = 0;
                    }
                    g_mutex_unlock(&app->fb_lock);
                    if (rc == TD_FRAME_VIDEO) {
                        td_send_cmd(app, "ok");
                        queue_ui_sync(app);
                    }
                }
            }
            free(payload);
        }

        g_mutex_lock(&app->ws_write_lock);
        if (app->ws_fd >= 0) {
            close(app->ws_fd);
            app->ws_fd = -1;
        }
        g_mutex_unlock(&app->ws_write_lock);

        if (app->running) {
            g_mutex_lock(&app->fb_lock);
            snprintf(app->status_text, sizeof(app->status_text), "Reconnecting...");
            g_mutex_unlock(&app->fb_lock);
            queue_ui_sync(app);
            g_usleep(200000);
        }
    }
    return NULL;
}

static gboolean on_canvas_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    td_app_t *app = (td_app_t *)data;
    int ww = gtk_widget_get_allocated_width(widget);
    int wh = gtk_widget_get_allocated_height(widget);

    cairo_set_source_rgb(cr, 11.0 / 255.0, 15.0 / 255.0, 25.0 / 255.0);
    cairo_paint(cr);

    g_mutex_lock(&app->fb_lock);
    if (app->fb.pixels && app->fb.width > 0 && app->fb.height > 0) {
        int fw = app->fb.width;
        int fh = app->fb.height;
        double sx = (double)ww / (double)fw;
        double sy = (double)wh / (double)fh;
        double scale = sx < sy ? sx : sy;
        double ox = ((double)ww - scale * (double)fw) * 0.5;
        double oy = ((double)wh - scale * (double)fh) * 0.5;

        cairo_surface_t *surf = cairo_image_surface_create_for_data(
            (unsigned char *)app->fb.pixels,
            CAIRO_FORMAT_RGB24,
            fw,
            fh,
            fw * 4
        );
        cairo_save(cr);
        cairo_translate(cr, ox, oy);
        cairo_scale(cr, scale, scale);
        cairo_set_source_surface(cr, surf, 0.0, 0.0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_surface_destroy(surf);
    }
    g_mutex_unlock(&app->fb_lock);
    return FALSE;
}

static gboolean map_event_coords(td_app_t *app, double ex, double ey, int *dx, int *dy) {
    int ww = gtk_widget_get_allocated_width(app->canvas);
    int wh = gtk_widget_get_allocated_height(app->canvas);
    int fw = 0, fh = 0;
    g_mutex_lock(&app->fb_lock);
    fw = app->fb.width;
    fh = app->fb.height;
    g_mutex_unlock(&app->fb_lock);
    return td_map_widget_to_device_coords(ww, wh, fw, fh, ex, ey, dx, dy) == 0;
}

static gboolean on_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    td_app_t *app = (td_app_t *)data;
    gtk_widget_grab_focus(widget);
    if (ev->button == 3) {
        td_send_key_tap(app, 4, 0); // Right-click -> Android Back
        return TRUE;
    }
    if (ev->button == 1) {
        int dx = 0, dy = 0;
        if (map_event_coords(app, ev->x, ev->y, &dx, &dy)) {
            app->pointer_down = 1;
            char cmd[64];
            snprintf(cmd, sizeof(cmd), "t 0 %d %d", dx, dy);
            td_send_cmd(app, cmd);
        }
        return TRUE;
    }
    return FALSE;
}

static gboolean on_motion_notify(GtkWidget *widget, GdkEventMotion *ev, gpointer data) {
    (void)widget;
    td_app_t *app = (td_app_t *)data;
    if (!app->pointer_down) return FALSE;
    int dx = 0, dy = 0;
    if (map_event_coords(app, ev->x, ev->y, &dx, &dy)) {
        char cmd[64];
        snprintf(cmd, sizeof(cmd), "t 2 %d %d", dx, dy);
        td_send_cmd(app, cmd);
    }
    return TRUE;
}

static gboolean on_button_release(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    (void)widget;
    td_app_t *app = (td_app_t *)data;
    if (ev->button == 1 && app->pointer_down) {
        app->pointer_down = 0;
        int dx = 0, dy = 0;
        if (map_event_coords(app, ev->x, ev->y, &dx, &dy)) {
            char cmd[64];
            snprintf(cmd, sizeof(cmd), "t 1 %d %d", dx, dy);
            td_send_cmd(app, cmd);
        }
        return TRUE;
    }
    return FALSE;
}

static gboolean on_scroll_event(GtkWidget *widget, GdkEventScroll *ev, gpointer data) {
    (void)widget;
    td_app_t *app = (td_app_t *)data;
    int dx = 0, dy = 0;
    if (!map_event_coords(app, ev->x, ev->y, &dx, &dy)) return FALSE;

    double sx = 0.0, sy = 0.0;
    if (ev->direction == GDK_SCROLL_UP) sy = -1.0;
    else if (ev->direction == GDK_SCROLL_DOWN) sy = 1.0;
    else if (ev->direction == GDK_SCROLL_LEFT) sx = -1.0;
    else if (ev->direction == GDK_SCROLL_RIGHT) sx = 1.0;
    else if (ev->direction == GDK_SCROLL_SMOOTH) {
        gdk_event_get_scroll_deltas((const GdkEvent *)ev, &sx, &sy);
    }
    if (sx == 0.0 && sy == 0.0) return FALSE;

    double wx = -fmax(-120.0, fmin(120.0, sx * 60.0)) * 1.4;
    double wy = -fmax(-120.0, fmin(120.0, sy * 60.0)) * 1.4;
    int fling = (fabs(sx) + fabs(sy)) >= 0.8 ? 1 : 0;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "w %d %d %.1f %.1f %d", dx, dy, wx, wy, fling);
    td_send_cmd(app, cmd);
    return TRUE;
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)widget;
    td_app_t *app = (td_app_t *)data;
    int ctrl = (ev->state & GDK_CONTROL_MASK) != 0;
    int shift = (ev->state & GDK_SHIFT_MASK) != 0;

    if (ev->keyval == GDK_KEY_F11) {
        app->is_fullscreen = !app->is_fullscreen;
        if (app->is_fullscreen) gtk_window_fullscreen(GTK_WINDOW(app->window));
        else gtk_window_unfullscreen(GTK_WINDOW(app->window));
        return TRUE;
    }

    if (ctrl && (ev->keyval == GDK_KEY_v || ev->keyval == GDK_KEY_V)) {
        GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
        gchar *txt = gtk_clipboard_wait_for_text(cb);
        if (txt && *txt) {
            gchar *msg = g_strdup_printf("x %s", txt);
            td_send_cmd(app, msg);
            g_free(msg);
        }
        g_free(txt);
        return TRUE;
    }

    int akey = td_map_gdk_key_to_android(ev->keyval);
    if (akey > 0) {
        char cmd[64];
        snprintf(cmd, sizeof(cmd), "k 0 %d %d", akey, shift ? 1 : 0);
        td_send_cmd(app, cmd);
        return TRUE;
    }

    uint32_t uc = gdk_keyval_to_unicode(ev->keyval);
    if (uc >= 32 && !ctrl) {
        char utf8[8] = {0};
        int len = g_unichar_to_utf8(uc, utf8);
        utf8[len] = '\0';
        char cmd[32];
        snprintf(cmd, sizeof(cmd), "x %s", utf8);
        td_send_cmd(app, cmd);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_key_release(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)widget;
    td_app_t *app = (td_app_t *)data;
    int shift = (ev->state & GDK_SHIFT_MASK) != 0;
    int akey = td_map_gdk_key_to_android(ev->keyval);
    if (akey > 0) {
        char cmd[64];
        snprintf(cmd, sizeof(cmd), "k 1 %d %d", akey, shift ? 1 : 0);
        td_send_cmd(app, cmd);
        return TRUE;
    }
    return FALSE;
}

static void on_drag_data_received(
    GtkWidget *widget,
    GdkDragContext *context,
    gint x,
    gint y,
    GtkSelectionData *sel,
    guint info,
    guint time,
    gpointer data
) {
    (void)widget; (void)x; (void)y; (void)info;
    td_app_t *app = (td_app_t *)data;
    gchar **uris = gtk_selection_data_get_uris(sel);
    gboolean ok = FALSE;
    if (uris) {
        for (int i = 0; uris[i] != NULL; i++) {
            gchar *local_path = g_filename_from_uri(uris[i], NULL, NULL);
            if (local_path) {
                start_async_file_drop(app, local_path);
                g_free(local_path);
                ok = TRUE;
            }
        }
        g_strfreev(uris);
    }
    gtk_drag_finish(context, ok, FALSE, time);
}

static void on_btn_back(GtkButton *btn, gpointer data) {
    (void)btn;
    td_app_t *app = (td_app_t *)data;
    td_send_key_tap(app, 4, 0);
    gtk_widget_grab_focus(app->canvas);
}

static void on_btn_home(GtkButton *btn, gpointer data) {
    (void)btn;
    td_app_t *app = (td_app_t *)data;
    td_send_key_tap(app, 3, 0);
    gtk_widget_grab_focus(app->canvas);
}

static void on_btn_rotate(GtkButton *btn, gpointer data) {
    (void)btn;
    td_app_t *app = (td_app_t *)data;
    td_send_cmd(app, "turn");
    gtk_widget_grab_focus(app->canvas);
}

static void on_btn_fullscreen(GtkButton *btn, gpointer data) {
    (void)btn;
    td_app_t *app = (td_app_t *)data;
    app->is_fullscreen = !app->is_fullscreen;
    if (app->is_fullscreen) gtk_window_fullscreen(GTK_WINDOW(app->window));
    else gtk_window_unfullscreen(GTK_WINDOW(app->window));
    gtk_widget_grab_focus(app->canvas);
}

static void on_apk_chooser_response(GtkNativeDialog *dlg, gint response_id, gpointer data) {
    td_app_t *app = (td_app_t *)data;
    if (response_id == GTK_RESPONSE_ACCEPT) {
        char *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fname) {
            start_async_file_drop(app, fname);
            g_free(fname);
        }
    }
    app->apk_chooser = NULL;
    g_object_unref(dlg);
}

static void on_btn_open_apk(GtkButton *btn, gpointer data) {
    (void)btn;
    td_app_t *app = (td_app_t *)data;
    if (app->apk_chooser != NULL) return;

    GtkFileChooserNative *chooser = gtk_file_chooser_native_new(
        "Open Android Package (.apk)",
        GTK_WINDOW(app->window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "Install & Run",
        "Cancel"
    );
    gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser), TRUE);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Android Packages (*.apk, *.xapk, *.apks)");
    gtk_file_filter_add_pattern(flt, "*.apk");
    gtk_file_filter_add_pattern(flt, "*.APK");
    gtk_file_filter_add_pattern(flt, "*.xapk");
    gtk_file_filter_add_pattern(flt, "*.apks");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), flt);
    gtk_file_chooser_set_filter(GTK_FILE_CHOOSER(chooser), flt);

    GtkFileFilter *all_flt = gtk_file_filter_new();
    gtk_file_filter_set_name(all_flt, "All Files");
    gtk_file_filter_add_pattern(all_flt, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), all_flt);

    app->apk_chooser = chooser;
    g_signal_connect(chooser, "response", G_CALLBACK(on_apk_chooser_response), app);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
}

static void on_window_destroy(GtkWidget *widget, gpointer data) {
    (void)widget;
    td_app_t *app = (td_app_t *)data;
    app->running = 0;

    g_mutex_lock(&app->upload_lock);
    g_cond_broadcast(&app->upload_cond);
    g_mutex_unlock(&app->upload_lock);

    g_mutex_lock(&app->ws_write_lock);
    if (app->ws_fd >= 0) {
        shutdown(app->ws_fd, 2);
        close(app->ws_fd);
        app->ws_fd = -1;
    }
    g_mutex_unlock(&app->ws_write_lock);

    if (app->child_pid > 1) {
        kill(app->child_pid, SIGTERM);
    }
    gtk_main_quit();
}

static void apply_mutara_slate_css(void) {
    GtkCssProvider *prov = gtk_css_provider_new();
    const char *css =
        "window.td-window { background-color: #0B0F19; color: #F8FAFC; }"
        "box.td-toolbar { background-color: #111827; border-top: 1px solid #1E293B; padding: 6px 10px; }"
        "button.td-btn { background-image: none; background-color: #182235; color: #F1F5F9;"
        "  border: 1px solid #334155; border-radius: 8px; padding: 4px 10px; min-height: 28px; }"
        "button.td-btn:hover { background-color: #2563EB; border-color: #3B82F6; color: #FFFFFF; }"
        "label.td-status { color: #38BDF8; font-size: 11.5px; }";
    gtk_css_provider_load_from_data(prov, css, -1, NULL);
    GdkScreen *scr = gdk_screen_get_default();
    if (scr) {
        gtk_style_context_add_provider_for_screen(
            scr,
            GTK_STYLE_PROVIDER(prov),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }
    g_object_unref(prov);
}

int main(int argc, char **argv) {
    uint16_t port = 0;
    pid_t child_pid = 0;
    const char *win_title = "Mutara Android Runner (TinyDroid)";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            const char *raw_p = argv[++i];
            char *endp = NULL;
            errno = 0;
            long parsed = strtol(raw_p, &endp, 10);
            if (errno != 0 || !endp || *endp != '\0' || parsed < 1 || parsed > 65535) {
                fprintf(stderr, "mutara-tinydroid-view: invalid --port '%s' (expected 1..65535)\n", raw_p);
                return 2;
            }
            port = (uint16_t)parsed;
        } else if (strcmp(argv[i], "--child-pid") == 0 && i + 1 < argc) {
            child_pid = (pid_t)atol(argv[++i]);
        } else if (strcmp(argv[i], "--title") == 0 && i + 1 < argc) {
            win_title = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: mutara-tinydroid-view --port <PORT> [--child-pid <PID>] [--title <TITLE>]\n");
            return 0;
        }
    }

    if (port == 0) {
        fprintf(stderr, "mutara-tinydroid-view: --port <PORT> is required\n");
        return 2;
    }

    gtk_init(&argc, &argv);
    apply_mutara_slate_css();

    td_app_t app;
    memset(&app, 0, sizeof(app));
    app.port = port;
    app.child_pid = child_pid;
    app.running = 1;
    app.ws_fd = -1;
    snprintf(app.status_text, sizeof(app.status_text), "Starting TinyDroid...");
    g_mutex_init(&app.fb_lock);
    g_mutex_init(&app.ws_write_lock);
    g_mutex_init(&app.upload_lock);
    g_cond_init(&app.upload_cond);
    td_framebuffer_init(&app.fb);
    td_audio_init(&app.audio);

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), win_title);
    gtk_window_set_default_size(GTK_WINDOW(app.window), 420, 740);
    gtk_window_set_icon_name(GTK_WINDOW(app.window), "android-package-archive");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.window), "td-window");

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(app.window), vbox);

    app.canvas = gtk_drawing_area_new();
    gtk_widget_set_hexpand(app.canvas, TRUE);
    gtk_widget_set_vexpand(app.canvas, TRUE);
    gtk_widget_set_can_focus(app.canvas, TRUE);
    gtk_widget_add_events(
        app.canvas,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK |
        GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK
    );
    GtkTargetEntry dnd_targets[] = { { "text/uri-list", 0, 0 } };
    gtk_drag_dest_set(app.canvas, GTK_DEST_DEFAULT_ALL, dnd_targets, 1, GDK_ACTION_COPY);

    g_signal_connect(app.canvas, "draw", G_CALLBACK(on_canvas_draw), &app);
    g_signal_connect(app.canvas, "button-press-event", G_CALLBACK(on_button_press), &app);
    g_signal_connect(app.canvas, "motion-notify-event", G_CALLBACK(on_motion_notify), &app);
    g_signal_connect(app.canvas, "button-release-event", G_CALLBACK(on_button_release), &app);
    g_signal_connect(app.canvas, "scroll-event", G_CALLBACK(on_scroll_event), &app);
    g_signal_connect(app.canvas, "key-press-event", G_CALLBACK(on_key_press), &app);
    g_signal_connect(app.canvas, "key-release-event", G_CALLBACK(on_key_release), &app);
    g_signal_connect(app.canvas, "drag-data-received", G_CALLBACK(on_drag_data_received), &app);
    gtk_box_pack_start(GTK_BOX(vbox), app.canvas, TRUE, TRUE, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(toolbar), "td-toolbar");

    GtkWidget *btn_back = gtk_button_new_with_label("Back");
    GtkWidget *btn_home = gtk_button_new_with_label("Home");
    GtkWidget *btn_rot = gtk_button_new_with_label("Rotate");
    GtkWidget *btn_apk = gtk_button_new_with_label("Open .apk");
    app.fs_btn = gtk_button_new_with_label("Fullscreen");

    GtkWidget *btns[] = { btn_back, btn_home, btn_rot, btn_apk, app.fs_btn };
    for (size_t i = 0; i < sizeof(btns) / sizeof(btns[0]); i++) {
        gtk_style_context_add_class(gtk_widget_get_style_context(btns[i]), "td-btn");
        gtk_box_pack_start(GTK_BOX(toolbar), btns[i], FALSE, FALSE, 0);
    }

    app.status_lbl = gtk_label_new(app.status_text);
    gtk_label_set_ellipsize(GTK_LABEL(app.status_lbl), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(app.status_lbl, GTK_ALIGN_END);
    gtk_widget_set_hexpand(app.status_lbl, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.status_lbl), "td-status");
    gtk_box_pack_end(GTK_BOX(toolbar), app.status_lbl, TRUE, TRUE, 4);

    g_signal_connect(btn_back, "clicked", G_CALLBACK(on_btn_back), &app);
    g_signal_connect(btn_home, "clicked", G_CALLBACK(on_btn_home), &app);
    g_signal_connect(btn_rot, "clicked", G_CALLBACK(on_btn_rotate), &app);
    g_signal_connect(btn_apk, "clicked", G_CALLBACK(on_btn_open_apk), &app);
    g_signal_connect(app.fs_btn, "clicked", G_CALLBACK(on_btn_fullscreen), &app);
    g_signal_connect(app.window, "destroy", G_CALLBACK(on_window_destroy), &app);

    gtk_box_pack_end(GTK_BOX(vbox), toolbar, FALSE, FALSE, 0);
    gtk_widget_show_all(app.window);
    gtk_widget_grab_focus(app.canvas);

    app.ws_thread = g_thread_new("td-ws", ws_reader_thread, &app);
    gtk_main();

    if (app.ws_thread) {
        g_thread_join(app.ws_thread);
    }
    GThread *final_upload = NULL;
    g_mutex_lock(&app.upload_lock);
    final_upload = app.upload_thread;
    app.upload_thread = NULL;
    g_mutex_unlock(&app.upload_lock);
    if (final_upload) {
        g_thread_join(final_upload);
    }
    td_audio_close(&app.audio);
    td_framebuffer_free(&app.fb);
    g_cond_clear(&app.upload_cond);
    g_mutex_clear(&app.upload_lock);
    g_mutex_clear(&app.ws_write_lock);
    g_mutex_clear(&app.fb_lock);
    return 0;
}

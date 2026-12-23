/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "gesture.h"
#include "libinput_dl.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <glib.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <unistd.h>

#define MAX_TOUCHPAD_DEVS 16

typedef struct {
    char dev_path[300];
    struct libinput_device *dev;
} TouchpadSlot;

struct MutaraGestureWatcher {
    MutaraLibinputApi api;
    struct libinput *li;
    struct libinput_interface li_iface;
    TouchpadSlot slots[MAX_TOUCHPAD_DEVS];
    int slot_count;
    guint li_source_id;
    int inotify_fd;
    int inotify_wd;
    guint inotify_source_id;
    guint rescan_timer_id;
    bool enabled;
    bool logged_perm_hint;
    MutaraSwipeTracker tracker;
    MutaraGestureCallback callback;
    void *user_data;
};

static bool load_libinput_api(MutaraLibinputApi *api) {
    memset(api, 0, sizeof(*api));
    api->handle = dlopen("libinput.so.10", RTLD_LAZY);
    if (!api->handle) {
        return false;
    }

    typedef union {
        void *p;
        struct libinput *(*fn_create)(const struct libinput_interface *, void *);
        struct libinput_device *(*fn_add)(struct libinput *, const char *);
        void (*fn_rem)(struct libinput_device *);
        int (*fn_fd)(struct libinput *);
        int (*fn_disp)(struct libinput *);
        struct libinput_event *(*fn_ev)(struct libinput *);
        void (*fn_ev_dest)(struct libinput_event *);
        int (*fn_ev_type)(struct libinput_event *);
        struct libinput_event_gesture *(*fn_get_gest)(struct libinput_event *);
        int (*fn_gest_int)(struct libinput_event_gesture *);
        double (*fn_gest_dbl)(struct libinput_event_gesture *);
        int (*fn_dev_cap)(struct libinput_device *, int);
        struct libinput *(*fn_unref)(struct libinput *);
    } SymCast;

    struct {
        const char *name;
        void **out_slot;
    } table[] = {
        {"libinput_path_create_context", (void **)&api->path_create_context},
        {"libinput_path_add_device", (void **)&api->path_add_device},
        {"libinput_path_remove_device", (void **)&api->path_remove_device},
        {"libinput_get_fd", (void **)&api->get_fd},
        {"libinput_dispatch", (void **)&api->dispatch},
        {"libinput_get_event", (void **)&api->get_event},
        {"libinput_event_destroy", (void **)&api->event_destroy},
        {"libinput_event_get_type", (void **)&api->event_get_type},
        {"libinput_event_get_gesture_event", (void **)&api->event_get_gesture_event},
        {"libinput_event_gesture_get_finger_count", (void **)&api->gesture_get_finger_count},
        {"libinput_event_gesture_get_cancelled", (void **)&api->gesture_get_cancelled},
        {"libinput_event_gesture_get_dx_unaccelerated", (void **)&api->gesture_get_dx_unaccel},
        {"libinput_event_gesture_get_dy_unaccelerated", (void **)&api->gesture_get_dy_unaccel},
        {"libinput_device_has_capability", (void **)&api->device_has_capability},
        {"libinput_unref", (void **)&api->unref},
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        SymCast u;
        u.p = dlsym(api->handle, table[i].name);
        if (!u.p) {
            dlclose(api->handle);
            memset(api, 0, sizeof(*api));
            return false;
        }
        *table[i].out_slot = u.p;
    }
    return true;
}

static bool sysfs_read_line(const char *path, char *out, size_t cap) {
    FILE *fp = fopen(path, "re");
    if (!fp) {
        return false;
    }
    bool ok = fgets(out, (int)cap, fp) != NULL;
    fclose(fp);
    if (ok) {
        size_t len = strlen(out);
        while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r')) {
            out[--len] = '\0';
        }
    }
    return ok;
}

static bool is_sysfs_touchpad_node(const char *ev_name) {
    if (strncmp(ev_name, "event", 5) != 0) {
        return false;
    }
    char props_path[PATH_MAX], abs_path[PATH_MAX], props_str[64], abs_str[128];
    snprintf(props_path, sizeof(props_path), "/sys/class/input/%s/device/properties", ev_name);
    if (!sysfs_read_line(props_path, props_str, sizeof(props_str))) {
        return false;
    }
    unsigned long props = strtoul(props_str, NULL, 16);
    if ((props & 0x1UL) == 0) {
        /* Requires INPUT_PROP_POINTER (0x01) */
        return false;
    }
    if ((props & 0x4UL) != 0) {
        /* INPUT_PROP_BUTTONPAD explicitly identifies clickpad touchpads */
        return true;
    }
    /* Classic separate-button touchpads advertise KEY BTN_TOOL_DOUBLETAP (bit 333) + ABS_MT */
    snprintf(abs_path, sizeof(abs_path), "/sys/class/input/%s/device/capabilities/abs", ev_name);
    if (!sysfs_read_line(abs_path, abs_str, sizeof(abs_str))) {
        return false;
    }
    return strlen(abs_str) > 8;
}

static int li_open_restricted(const char *path, int flags, void *user_data) {
    MutaraGestureWatcher *gw = (MutaraGestureWatcher *)user_data;
    int fd = open(path, flags | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        int err = errno;
        if (err == EACCES && gw && !gw->logged_perm_hint) {
            gw->logged_perm_hint = true;
            fprintf(
                stderr,
                "mutara-osd: cannot read %s (apply 70-mutara-touchpad-gesture.rules via apply-live-osd-system.sh)\n",
                path
            );
        }
        return -err;
    }
    return fd;
}

static void li_close_restricted(int fd, void *user_data) {
    (void)user_data;
    if (fd >= 0) {
        close(fd);
    }
}

static void clear_touchpad_slots(MutaraGestureWatcher *gw) {
    for (int i = 0; i < gw->slot_count; i++) {
        if (gw->slots[i].dev && gw->api.path_remove_device) {
            gw->api.path_remove_device(gw->slots[i].dev);
        }
    }
    gw->slot_count = 0;
    memset(gw->slots, 0, sizeof(gw->slots));
}

static bool has_slot(const MutaraGestureWatcher *gw, const char *dev_path) {
    for (int i = 0; i < gw->slot_count; i++) {
        if (strcmp(gw->slots[i].dev_path, dev_path) == 0) {
            return true;
        }
    }
    return false;
}

static void scan_touchpad_devices(MutaraGestureWatcher *gw) {
    if (!gw || !gw->li) {
        return;
    }
    /* Remove vanished nodes first */
    for (int i = gw->slot_count - 1; i >= 0; i--) {
        if (access(gw->slots[i].dev_path, F_OK) != 0) {
            if (gw->slots[i].dev) {
                gw->api.path_remove_device(gw->slots[i].dev);
            }
            if (i < gw->slot_count - 1) {
                gw->slots[i] = gw->slots[gw->slot_count - 1];
            }
            gw->slot_count--;
        }
    }

    DIR *dp = opendir("/sys/class/input");
    if (!dp) {
        return;
    }
    struct dirent *ent = NULL;
    while ((ent = readdir(dp)) != NULL && gw->slot_count < MAX_TOUCHPAD_DEVS) {
        if (!is_sysfs_touchpad_node(ent->d_name)) {
            continue;
        }
        char dev_path[300];
        int pn = snprintf(dev_path, sizeof(dev_path), "/dev/input/%s", ent->d_name);
        if (pn <= 0 || (size_t)pn >= sizeof(dev_path)) {
            continue;
        }
        if (has_slot(gw, dev_path)) {
            continue;
        }
        struct libinput_device *dev = gw->api.path_add_device(gw->li, dev_path);
        if (!dev) {
            continue;
        }
        if (!gw->api.device_has_capability(dev, MUTARA_LI_DEV_CAP_GESTURE)) {
            gw->api.path_remove_device(dev);
            continue;
        }
        TouchpadSlot *slot = &gw->slots[gw->slot_count++];
        snprintf(slot->dev_path, sizeof(slot->dev_path), "%s", dev_path);
        slot->dev = dev;
    }
    closedir(dp);
}

static gboolean on_libinput_fd_ready(gint fd, GIOCondition cond, gpointer user_data) {
    (void)fd;
    (void)cond;
    MutaraGestureWatcher *gw = (MutaraGestureWatcher *)user_data;
    if (!gw || !gw->li) {
        return G_SOURCE_REMOVE;
    }
    gw->api.dispatch(gw->li);
    struct libinput_event *ev = NULL;
    while ((ev = gw->api.get_event(gw->li)) != NULL) {
        int type = gw->api.event_get_type(ev);
        if (type == MUTARA_LI_EVENT_GESTURE_SWIPE_BEGIN ||
            type == MUTARA_LI_EVENT_GESTURE_SWIPE_UPDATE ||
            type == MUTARA_LI_EVENT_GESTURE_SWIPE_END) {
            struct libinput_event_gesture *gev = gw->api.event_get_gesture_event(ev);
            if (gev) {
                int fingers = gw->api.gesture_get_finger_count(gev);
                if (!gw->enabled) {
                    mutara_swipe_end(&gw->tracker, true);
                } else if (type == MUTARA_LI_EVENT_GESTURE_SWIPE_BEGIN) {
                    mutara_swipe_begin(&gw->tracker, fingers);
                } else if (type == MUTARA_LI_EVENT_GESTURE_SWIPE_UPDATE) {
                    double dx = gw->api.gesture_get_dx_unaccel(gev);
                    double dy = gw->api.gesture_get_dy_unaccel(gev);
                    MutaraSwipeAction act = mutara_swipe_update(&gw->tracker, fingers, dx, dy);
                    if (act != MUTARA_SWIPE_NONE && gw->callback) {
                        gw->callback(act, gw->user_data);
                    }
                } else {
                    bool cancelled = gw->api.gesture_get_cancelled(gev) != 0;
                    mutara_swipe_end(&gw->tracker, cancelled);
                }
            }
        }
        gw->api.event_destroy(ev);
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_hotplug_rescan_timer(gpointer user_data) {
    MutaraGestureWatcher *gw = (MutaraGestureWatcher *)user_data;
    gw->rescan_timer_id = 0;
    scan_touchpad_devices(gw);
    return G_SOURCE_REMOVE;
}

static gboolean on_dev_input_inotify(gint fd, GIOCondition cond, gpointer user_data) {
    (void)cond;
    MutaraGestureWatcher *gw = (MutaraGestureWatcher *)user_data;
    _Alignas(struct inotify_event) char buf[1024];
    ssize_t n;
    bool changed = false;
    for (;;) {
        n = read(fd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }
        size_t off = 0;
        while (off + sizeof(struct inotify_event) <= (size_t)n) {
            const struct inotify_event *ie = (const struct inotify_event *)(buf + off);
            if ((ie->mask & IN_Q_OVERFLOW) != 0 ||
                (ie->len > 0 && strncmp(ie->name, "event", 5) == 0)) {
                changed = true;
            }
            off += sizeof(struct inotify_event) + ie->len;
        }
    }
    if (changed) {
        if (gw->rescan_timer_id != 0) {
            g_source_remove(gw->rescan_timer_id);
        }
        /* Brief delay lets udev finish applying uaccess ACL on newly attached/retriggered device */
        gw->rescan_timer_id = g_timeout_add(200, on_hotplug_rescan_timer, gw);
    }
    return G_SOURCE_CONTINUE;
}

MutaraGestureWatcher *mutara_gesture_watcher_start(
    MutaraGestureCallback cb,
    void *user_data,
    bool initially_enabled
) {
    MutaraGestureWatcher *gw = calloc(1, sizeof(*gw));
    if (!gw) {
        return NULL;
    }
    gw->inotify_fd = -1;
    gw->inotify_wd = -1;
    gw->enabled = initially_enabled;
    gw->callback = cb;
    gw->user_data = user_data;

    if (!load_libinput_api(&gw->api)) {
        free(gw);
        return NULL;
    }

    gw->li_iface.open_restricted = li_open_restricted;
    gw->li_iface.close_restricted = li_close_restricted;
    gw->li = gw->api.path_create_context(&gw->li_iface, gw);
    if (!gw->li) {
        dlclose(gw->api.handle);
        free(gw);
        return NULL;
    }

    scan_touchpad_devices(gw);
    int li_fd = gw->api.get_fd(gw->li);
    if (li_fd >= 0) {
        gw->li_source_id = g_unix_fd_add(
            li_fd, G_IO_IN | G_IO_HUP | G_IO_ERR, on_libinput_fd_ready, gw
        );
    }

    int inf = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (inf >= 0) {
        int wd = inotify_add_watch(inf, "/dev/input", IN_CREATE | IN_DELETE | IN_ATTRIB);
        if (wd >= 0) {
            gw->inotify_fd = inf;
            gw->inotify_wd = wd;
            gw->inotify_source_id = g_unix_fd_add(
                inf, G_IO_IN | G_IO_HUP | G_IO_ERR, on_dev_input_inotify, gw
            );
        } else {
            close(inf);
        }
    }
    return gw;
}

void mutara_gesture_watcher_set_enabled(MutaraGestureWatcher *gw, bool enabled) {
    if (!gw) {
        return;
    }
    gw->enabled = enabled;
    if (!enabled) {
        mutara_swipe_end(&gw->tracker, true);
    }
}

void mutara_gesture_watcher_stop(MutaraGestureWatcher *gw) {
    if (!gw) {
        return;
    }
    if (gw->rescan_timer_id != 0) {
        g_source_remove(gw->rescan_timer_id);
        gw->rescan_timer_id = 0;
    }
    if (gw->li_source_id != 0) {
        g_source_remove(gw->li_source_id);
        gw->li_source_id = 0;
    }
    if (gw->inotify_source_id != 0) {
        g_source_remove(gw->inotify_source_id);
        gw->inotify_source_id = 0;
    }
    if (gw->inotify_fd >= 0) {
        if (gw->inotify_wd >= 0) {
            inotify_rm_watch(gw->inotify_fd, gw->inotify_wd);
        }
        close(gw->inotify_fd);
        gw->inotify_fd = -1;
    }
    clear_touchpad_slots(gw);
    if (gw->li) {
        gw->api.unref(gw->li);
        gw->li = NULL;
    }
    if (gw->api.handle) {
        dlclose(gw->api.handle);
        gw->api.handle = NULL;
    }
    free(gw);
}

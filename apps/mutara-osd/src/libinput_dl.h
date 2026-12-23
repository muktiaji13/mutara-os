/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_LIBINPUT_DL_H
#define MUTARA_LIBINPUT_DL_H

#ifdef __cplusplus
extern "C" {
#endif

struct libinput;
struct libinput_device;
struct libinput_event;
struct libinput_event_gesture;

struct libinput_interface {
    int (*open_restricted)(const char *path, int flags, void *user_data);
    void (*close_restricted)(int fd, void *user_data);
};

/* Exact ABI constants from libinput.h (libinput >= 1.15, verified against libinput 1.20.0) */
enum {
    MUTARA_LI_DEV_CAP_GESTURE = 5
};

enum {
    MUTARA_LI_EVENT_NONE = 0,
    MUTARA_LI_EVENT_GESTURE_SWIPE_BEGIN = 800,
    MUTARA_LI_EVENT_GESTURE_SWIPE_UPDATE = 801,
    MUTARA_LI_EVENT_GESTURE_SWIPE_END = 802
};

typedef struct {
    void *handle;
    struct libinput *(*path_create_context)(
        const struct libinput_interface *iface,
        void *user_data
    );
    struct libinput_device *(*path_add_device)(struct libinput *li, const char *path);
    void (*path_remove_device)(struct libinput_device *dev);
    int (*get_fd)(struct libinput *li);
    int (*dispatch)(struct libinput *li);
    struct libinput_event *(*get_event)(struct libinput *li);
    void (*event_destroy)(struct libinput_event *ev);
    int (*event_get_type)(struct libinput_event *ev);
    struct libinput_event_gesture *(*event_get_gesture_event)(struct libinput_event *ev);
    int (*gesture_get_finger_count)(struct libinput_event_gesture *ev);
    int (*gesture_get_cancelled)(struct libinput_event_gesture *ev);
    double (*gesture_get_dx_unaccel)(struct libinput_event_gesture *ev);
    double (*gesture_get_dy_unaccel)(struct libinput_event_gesture *ev);
    int (*device_has_capability)(struct libinput_device *dev, int cap);
    struct libinput *(*unref)(struct libinput *li);
} MutaraLibinputApi;

#ifdef __cplusplus
}
#endif

#endif

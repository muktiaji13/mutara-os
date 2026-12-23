/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_DOCK_H
#define MUTARA_DOCK_H

#include "config_ui.h"
#include <X11/Xlib.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MutaraDock MutaraDock;
typedef void (*MutaraDockLaunchpadToggleFn)(void *user_data);
typedef bool (*MutaraDockIsObscuredFn)(void *user_data);

MutaraDock *mutara_dock_create(
    MutaraDockLaunchpadToggleFn on_launchpad_toggle,
    MutaraDockIsObscuredFn is_obscured_cb,
    void *user_data
);
void mutara_dock_destroy(MutaraDock *dock);

void mutara_dock_apply_config(
    MutaraDock *dock,
    Display *dpy,
    const MutaraEffectiveDesktopUi *eff_ui
);

void mutara_dock_notify_wm_event(MutaraDock *dock, Display *dpy);
void mutara_dock_populate_preview_mock(MutaraDock *dock, MutaraVisualStyle style);

#ifdef __cplusplus
}
#endif

#endif

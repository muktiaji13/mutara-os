/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_SWITCHER_H
#define MUTARA_SWITCHER_H

#include "config_ui.h"
#include "x11_windows.h"
#include <X11/Xlib.h>
#include <gtk/gtk.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MutaraSwitcher MutaraSwitcher;

typedef void (*MutaraSwitcherEmptyCb)(int current_ws, int ws_count, void *user_data);

MutaraSwitcher *mutara_switcher_create(
    MutaraSwitcherEmptyCb empty_cb,
    void *user_data
);
void mutara_switcher_destroy(MutaraSwitcher *sw);

bool mutara_switcher_is_open(const MutaraSwitcher *sw);
void mutara_switcher_open_or_step(
    MutaraSwitcher *sw,
    Display *xdpy,
    MutaraVisualStyle style,
    MutaraSwitcherMode mode,
    int step_dir,
    bool preview_mode
);
void mutara_switcher_close(MutaraSwitcher *sw, bool commit);
void mutara_switcher_populate_preview_mock(
    MutaraSwitcher *sw,
    MutaraVisualStyle style,
    MutaraSwitcherMode mode
);
GtkWidget *mutara_switcher_widget(MutaraSwitcher *sw);

#ifdef __cplusplus
}
#endif

#endif

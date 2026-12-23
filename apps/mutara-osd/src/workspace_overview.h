/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_WORKSPACE_OVERVIEW_H
#define MUTARA_WORKSPACE_OVERVIEW_H

#include "config_ui.h"
#include "x11_windows.h"
#include <X11/Xlib.h>
#include <gtk/gtk.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MutaraWorkspaceOverview MutaraWorkspaceOverview;

typedef void (*MutaraOverviewSwitchCb)(int target_ws, void *user_data);

MutaraWorkspaceOverview *mutara_overview_create(
    MutaraOverviewSwitchCb switch_cb,
    void *user_data
);
void mutara_overview_destroy(MutaraWorkspaceOverview *ov);

bool mutara_overview_is_open(const MutaraWorkspaceOverview *ov);
void mutara_overview_open(
    MutaraWorkspaceOverview *ov,
    Display *xdpy,
    MutaraVisualStyle style,
    int previous_ws,
    bool preview_mode
);
void mutara_overview_step(MutaraWorkspaceOverview *ov, int delta);
void mutara_overview_close(MutaraWorkspaceOverview *ov, bool commit);
void mutara_overview_populate_preview_mock(
    MutaraWorkspaceOverview *ov,
    MutaraVisualStyle style
);
GtkWidget *mutara_overview_widget(MutaraWorkspaceOverview *ov);

#ifdef __cplusplus
}
#endif

#endif

/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_LAUNCHPAD_H
#define MUTARA_LAUNCHPAD_H

#include "config_ui.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MutaraLaunchpad MutaraLaunchpad;

MutaraLaunchpad *mutara_launchpad_create(void);
void mutara_launchpad_destroy(MutaraLaunchpad *lp);
bool mutara_launchpad_is_open(const MutaraLaunchpad *lp);
void mutara_launchpad_open(MutaraLaunchpad *lp, MutaraVisualStyle style, bool preview_only);
void mutara_launchpad_toggle(MutaraLaunchpad *lp, MutaraVisualStyle style);
void mutara_launchpad_close(MutaraLaunchpad *lp);
void mutara_launchpad_set_style(MutaraLaunchpad *lp, MutaraVisualStyle style);
void mutara_launchpad_populate_preview_mock(MutaraLaunchpad *lp, MutaraVisualStyle style);

#ifdef __cplusplus
}
#endif

#endif

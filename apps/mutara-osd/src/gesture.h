/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_GESTURE_H
#define MUTARA_GESTURE_H

#include "osd_core.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*MutaraGestureCallback)(MutaraSwipeAction action, void *user_data);

typedef struct MutaraGestureWatcher MutaraGestureWatcher;

MutaraGestureWatcher *mutara_gesture_watcher_start(
    MutaraGestureCallback cb,
    void *user_data,
    bool initially_enabled
);
void mutara_gesture_watcher_set_enabled(MutaraGestureWatcher *gw, bool enabled);
void mutara_gesture_watcher_stop(MutaraGestureWatcher *gw);

#ifdef __cplusplus
}
#endif

#endif

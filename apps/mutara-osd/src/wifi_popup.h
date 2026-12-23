/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_WIFI_POPUP_H
#define MUTARA_WIFI_POPUP_H

#include "config_ui.h"
#include <gtk/gtk.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MutaraWifiPopup MutaraWifiPopup;

MutaraWifiPopup *mutara_wifi_popup_create(void);
void mutara_wifi_popup_destroy(MutaraWifiPopup *wp);
void mutara_wifi_popup_start_tray(MutaraWifiPopup *wp, MutaraVisualStyle initial_style);
void mutara_wifi_popup_set_style(MutaraWifiPopup *wp, MutaraVisualStyle style);
void mutara_wifi_popup_hide(MutaraWifiPopup *wp);
void mutara_wifi_popup_populate_preview_mock(
    MutaraWifiPopup *wp,
    MutaraVisualStyle style,
    bool wifi_enabled
);

#ifdef __cplusplus
}
#endif

#endif

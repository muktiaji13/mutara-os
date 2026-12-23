/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_WIFI_CORE_H
#define MUTARA_WIFI_CORE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUTARA_WIFI_MAX_APS 24
#define MUTARA_WIFI_SSID_CAP 128
#define MUTARA_WIFI_DEV_CAP 64

typedef struct {
    bool has_wifi_device;
    char wifi_device[MUTARA_WIFI_DEV_CAP];
    bool wifi_connected;
    char active_ssid[MUTARA_WIFI_SSID_CAP];
    bool ethernet_connected;
    char ethernet_device[MUTARA_WIFI_DEV_CAP];
    bool vpn_active;
    char vpn_name[MUTARA_WIFI_SSID_CAP];
} MutaraNetDeviceSummary;

typedef struct {
    bool in_use;
    char ssid[MUTARA_WIFI_SSID_CAP];
    bool secured;
    int signal;
    bool is_saved;
} MutaraWifiAp;

const char *mutara_wifi_toggle_button_label(bool wifi_enabled);
bool mutara_wifi_is_ignored_interface(const char *ifname, const char *iftype);
bool mutara_wifi_parse_radio(const char *line, bool *out_enabled);
int mutara_wifi_parse_devices(const char *text, MutaraNetDeviceSummary *out_summary);
int mutara_wifi_parse_saved_connections(
    const char *text,
    char out_ssids[][MUTARA_WIFI_SSID_CAP],
    int max_ssids
);
int mutara_wifi_parse_scan_list(
    const char *text,
    const char *const *saved_ssids,
    int saved_count,
    MutaraWifiAp *out_aps,
    int max_aps
);

#ifdef __cplusplus
}
#endif

#endif

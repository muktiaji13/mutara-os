/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wifi_core.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *mutara_wifi_toggle_button_label(bool wifi_enabled) {
    return wifi_enabled ? "Disable Wi-Fi" : "Enable Wi-Fi";
}

static void copy_str_trunc(char *dst, size_t dst_cap, const char *src) {
    if (!dst || dst_cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= dst_cap) {
        n = dst_cap - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool has_prefix(const char *s, const char *pfx) {
    return strncmp(s, pfx, strlen(pfx)) == 0;
}

bool mutara_wifi_is_ignored_interface(const char *ifname, const char *iftype) {
    if (!ifname || ifname[0] == '\0') {
        return true;
    }
    if (strcmp(ifname, "lo") == 0 ||
        has_prefix(ifname, "docker") ||
        has_prefix(ifname, "pterodactyl") ||
        has_prefix(ifname, "lxcbr") ||
        has_prefix(ifname, "veth") ||
        has_prefix(ifname, "br-") ||
        has_prefix(ifname, "virbr") ||
        has_prefix(ifname, "vh") ||
        has_prefix(ifname, "waydroid") ||
        has_prefix(ifname, "cni") ||
        has_prefix(ifname, "flannel")) {
        return true;
    }
    if (iftype && (strcmp(iftype, "loopback") == 0 ||
                   strcmp(iftype, "bridge") == 0 ||
                   strcmp(iftype, "dummy") == 0 ||
                   strcmp(iftype, "veth") == 0)) {
        return true;
    }
    return false;
}

bool mutara_wifi_parse_radio(const char *line, bool *out_enabled) {
    if (!line || !out_enabled) {
        return false;
    }
    while (*line && isspace((unsigned char)*line)) {
        line++;
    }
    if (strncmp(line, "enabled", 7) == 0) {
        *out_enabled = true;
        return true;
    }
    if (strncmp(line, "disabled", 8) == 0) {
        *out_enabled = false;
        return true;
    }
    return false;
}

static int split_nmcli_escaped_line(
    const char *line,
    size_t len,
    char fields[][256],
    int max_fields
) {
    if (max_fields <= 0) {
        return 0;
    }
    int fidx = 0;
    size_t pos = 0;
    fields[0][0] = '\0';

    for (size_t i = 0; i < len; i++) {
        char c = line[i];
        if (c == '\r' || c == '\n') {
            break;
        }
        if (c == '\\' && i + 1 < len && line[i + 1] != '\r' && line[i + 1] != '\n') {
            i++;
            if (pos + 1 < 256) {
                fields[fidx][pos++] = line[i];
                fields[fidx][pos] = '\0';
            }
        } else if (c == ':') {
            fields[fidx][pos] = '\0';
            if (fidx + 1 >= max_fields) {
                break;
            }
            fidx++;
            pos = 0;
            fields[fidx][0] = '\0';
        } else {
            if (pos + 1 < 256) {
                fields[fidx][pos++] = c;
                fields[fidx][pos] = '\0';
            }
        }
    }
    fields[fidx][pos] = '\0';
    return fidx + 1;
}

static bool is_all_whitespace(const char *s) {
    if (!s || *s == '\0') {
        return true;
    }
    for (const char *p = s; *p; p++) {
        if (!isspace((unsigned char)*p)) {
            return false;
        }
    }
    return true;
}

int mutara_wifi_parse_devices(const char *text, MutaraNetDeviceSummary *out_summary) {
    if (!out_summary) {
        return 0;
    }
    memset(out_summary, 0, sizeof(*out_summary));
    if (!text) {
        return 0;
    }

    int kept = 0;
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len > 0) {
            char fields[4][256];
            int nf = split_nmcli_escaped_line(p, len, fields, 4);
            if (nf >= 3) {
                const char *dev = fields[0];
                const char *type = fields[1];
                const char *state = fields[2];
                const char *conn = (nf >= 4) ? fields[3] : "";

                if (!mutara_wifi_is_ignored_interface(dev, type) &&
                    strcmp(state, "unmanaged") != 0) {
                    bool is_conn = strncmp(state, "connected", 9) == 0;
                    kept++;
                    if (strcmp(type, "wifi") == 0) {
                        if (!out_summary->has_wifi_device || is_conn) {
                            out_summary->has_wifi_device = true;
                            copy_str_trunc(
                                out_summary->wifi_device,
                                sizeof(out_summary->wifi_device),
                                dev
                            );
                        }
                        if (is_conn && !is_all_whitespace(conn)) {
                            out_summary->wifi_connected = true;
                            copy_str_trunc(
                                out_summary->active_ssid,
                                sizeof(out_summary->active_ssid),
                                conn
                            );
                        }
                    } else if (strcmp(type, "ethernet") == 0) {
                        if (is_conn) {
                            out_summary->ethernet_connected = true;
                            copy_str_trunc(
                                out_summary->ethernet_device,
                                sizeof(out_summary->ethernet_device),
                                dev
                            );
                        }
                    } else if (is_conn &&
                               (strcmp(type, "tun") == 0 ||
                                strcmp(type, "wireguard") == 0 ||
                                strcmp(type, "vpn") == 0)) {
                        if (!out_summary->vpn_active) {
                            out_summary->vpn_active = true;
                            copy_str_trunc(
                                out_summary->vpn_name,
                                sizeof(out_summary->vpn_name),
                                !is_all_whitespace(conn) ? conn : dev
                            );
                        }
                    }
                }
            }
        }
        if (!nl) {
            break;
        }
        p = nl + 1;
    }
    return kept;
}

int mutara_wifi_parse_saved_connections(
    const char *text,
    char out_ssids[][MUTARA_WIFI_SSID_CAP],
    int max_ssids
) {
    if (!text || !out_ssids || max_ssids <= 0) {
        return 0;
    }
    int count = 0;
    const char *p = text;
    while (*p && count < max_ssids) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len > 0) {
            char fields[2][256];
            int nf = split_nmcli_escaped_line(p, len, fields, 2);
            if (nf >= 2 && strcmp(fields[1], "802-11-wireless") == 0 &&
                !is_all_whitespace(fields[0])) {
                bool dup = false;
                for (int i = 0; i < count; i++) {
                    if (strcmp(out_ssids[i], fields[0]) == 0) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    copy_str_trunc(out_ssids[count], MUTARA_WIFI_SSID_CAP, fields[0]);
                    count++;
                }
            }
        }
        if (!nl) {
            break;
        }
        p = nl + 1;
    }
    return count;
}

static bool ap_comes_before(const MutaraWifiAp *a, const MutaraWifiAp *b) {
    if (a->in_use != b->in_use) {
        return a->in_use;
    }
    if (a->signal != b->signal) {
        return a->signal > b->signal;
    }
    return strcmp(a->ssid, b->ssid) < 0;
}

int mutara_wifi_parse_scan_list(
    const char *text,
    const char *const *saved_ssids,
    int saved_count,
    MutaraWifiAp *out_aps,
    int max_aps
) {
    if (!text || !out_aps || max_aps <= 0) {
        return 0;
    }
    int count = 0;
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len > 0) {
            char fields[4][256];
            int nf = split_nmcli_escaped_line(p, len, fields, 4);
            if (nf >= 4 && !is_all_whitespace(fields[1])) {
                bool in_use = strchr(fields[0], '*') != NULL;
                const char *ssid = fields[1];
                bool secured = !is_all_whitespace(fields[2]) && strcmp(fields[2], "--") != 0;
                int signal = atoi(fields[3]);
                if (signal < 0) {
                    signal = 0;
                } else if (signal > 100) {
                    signal = 100;
                }

                bool saved = false;
                for (int s = 0; s < saved_count && saved_ssids; s++) {
                    if (saved_ssids[s] && strcmp(saved_ssids[s], ssid) == 0) {
                        saved = true;
                        break;
                    }
                }

                int existing = -1;
                for (int i = 0; i < count; i++) {
                    if (strcmp(out_aps[i].ssid, ssid) == 0) {
                        existing = i;
                        break;
                    }
                }

                if (existing >= 0) {
                    if (in_use) {
                        out_aps[existing].in_use = true;
                    }
                    if (secured) {
                        out_aps[existing].secured = true;
                    }
                    if (saved) {
                        out_aps[existing].is_saved = true;
                    }
                    if (signal > out_aps[existing].signal) {
                        out_aps[existing].signal = signal;
                    }
                } else if (count < max_aps) {
                    memset(&out_aps[count], 0, sizeof(out_aps[count]));
                    out_aps[count].in_use = in_use;
                    copy_str_trunc(out_aps[count].ssid, sizeof(out_aps[count].ssid), ssid);
                    out_aps[count].secured = secured;
                    out_aps[count].signal = signal;
                    out_aps[count].is_saved = saved;
                    count++;
                }
            }
        }
        if (!nl) {
            break;
        }
        p = nl + 1;
    }

    for (int i = 1; i < count; i++) {
        MutaraWifiAp cur = out_aps[i];
        int j = i - 1;
        while (j >= 0 && ap_comes_before(&cur, &out_aps[j])) {
            out_aps[j + 1] = out_aps[j];
            j--;
        }
        out_aps[j + 1] = cur;
    }
    return count;
}

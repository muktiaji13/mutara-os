/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "launchpad_core.h"

#include <ctype.h>
#include <string.h>

static bool ascii_contains_icase(const char *haystack, const char *needle_lower) {
    if (!haystack || !needle_lower || needle_lower[0] == '\0') {
        return false;
    }
    size_t nlen = strlen(needle_lower);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               (char)tolower((unsigned char)p[i]) == needle_lower[i]) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

static bool ascii_eq_icase(const char *a, const char *b) {
    if (!a || !b) {
        return false;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

const char *mutara_launchpad_category_label(MutaraLaunchpadCategory cat) {
    switch (cat) {
        case MUTARA_LP_CAT_ALL:
            return "All";
        case MUTARA_LP_CAT_SYSTEM:
            return "System";
        case MUTARA_LP_CAT_DEV:
            return "Development";
        case MUTARA_LP_CAT_INTERNET:
            return "Internet";
        case MUTARA_LP_CAT_UTILITIES:
            return "Utilities";
        case MUTARA_LP_CAT_MEDIA:
            return "Media";
        default:
            return "All";
    }
}

MutaraLaunchpadCategory mutara_launchpad_classify_categories(const char *xdg_categories) {
    if (!xdg_categories || xdg_categories[0] == '\0') {
        return MUTARA_LP_CAT_UTILITIES;
    }
    bool saw_dev = false;
    bool saw_net = false;
    bool saw_media = false;
    bool saw_sys = false;

    const char *p = xdg_categories;
    while (*p) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        char tok[64];
        if (len > 0 && len < sizeof(tok)) {
            for (size_t i = 0; i < len; i++) {
                tok[i] = (char)tolower((unsigned char)p[i]);
            }
            tok[len] = '\0';
            if (strcmp(tok, "development") == 0 || strcmp(tok, "ide") == 0 ||
                strcmp(tok, "debugger") == 0) {
                saw_dev = true;
            } else if (strcmp(tok, "network") == 0 || strcmp(tok, "webbrowser") == 0 ||
                       strcmp(tok, "email") == 0 || strcmp(tok, "instantmessaging") == 0) {
                saw_net = true;
            } else if (strcmp(tok, "audiovideo") == 0 || strcmp(tok, "audio") == 0 ||
                       strcmp(tok, "video") == 0 || strcmp(tok, "graphics") == 0) {
                saw_media = true;
            } else if (strcmp(tok, "system") == 0 || strcmp(tok, "settings") == 0 ||
                       strcmp(tok, "security") == 0 || strcmp(tok, "monitor") == 0) {
                saw_sys = true;
            }
        }
        if (!semi) {
            break;
        }
        p = semi + 1;
    }

    if (saw_dev) {
        return MUTARA_LP_CAT_DEV;
    }
    if (saw_net) {
        return MUTARA_LP_CAT_INTERNET;
    }
    if (saw_media) {
        return MUTARA_LP_CAT_MEDIA;
    }
    if (saw_sys) {
        return MUTARA_LP_CAT_SYSTEM;
    }
    return MUTARA_LP_CAT_UTILITIES;
}

bool mutara_launchpad_should_include_id(const char *desktop_id, bool should_show) {
    if (!should_show || !desktop_id || desktop_id[0] == '\0') {
        return false;
    }
    if (ascii_eq_icase(desktop_id, "mutara-launchpad.desktop")) {
        return false;
    }
    return true;
}

bool mutara_launchpad_entry_matches(
    const char *name,
    const char *generic_name,
    const char *keywords,
    MutaraLaunchpadCategory item_cat,
    MutaraLaunchpadCategory filter_cat,
    const char *query
) {
    if (filter_cat != MUTARA_LP_CAT_ALL && item_cat != filter_cat) {
        return false;
    }
    if (!query) {
        return true;
    }
    while (*query && isspace((unsigned char)*query)) {
        query++;
    }
    size_t qlen = strlen(query);
    while (qlen > 0 && isspace((unsigned char)query[qlen - 1])) {
        qlen--;
    }
    if (qlen == 0) {
        return true;
    }
    char qlow[192];
    if (qlen >= sizeof(qlow)) {
        qlen = sizeof(qlow) - 1;
    }
    for (size_t i = 0; i < qlen; i++) {
        qlow[i] = (char)tolower((unsigned char)query[i]);
    }
    qlow[qlen] = '\0';

    return ascii_contains_icase(name, qlow) ||
           ascii_contains_icase(generic_name, qlow) ||
           ascii_contains_icase(keywords, qlow);
}

bool mutara_launchpad_strip_exec_codes(const char *raw_exec, char *out_cmd, size_t cap) {
    if (!out_cmd || cap < 2) {
        return false;
    }
    out_cmd[0] = '\0';
    if (!raw_exec || raw_exec[0] == '\0') {
        return false;
    }

    size_t out_i = 0;
    bool prev_space = true;
    for (size_t i = 0; raw_exec[i] != '\0' && out_i + 1 < cap; i++) {
        char ch = raw_exec[i];
        if (ch == '%') {
            char next = raw_exec[i + 1];
            if (next == '%') {
                out_cmd[out_i++] = '%';
                prev_space = false;
                i++;
                continue;
            }
            if (next != '\0' && strchr("fFuUdDnNickvm", next) != NULL) {
                i++;
                continue;
            }
        }
        if (isspace((unsigned char)ch)) {
            if (!prev_space) {
                out_cmd[out_i++] = ' ';
                prev_space = true;
            }
        } else {
            out_cmd[out_i++] = ch;
            prev_space = false;
        }
    }
    while (out_i > 0 && out_cmd[out_i - 1] == ' ') {
        out_i--;
    }
    out_cmd[out_i] = '\0';
    return out_i > 0;
}

void mutara_launchpad_paginate(
    int total_items,
    int page_size,
    int requested_page,
    int *out_page,
    int *out_total_pages,
    int *out_start_idx,
    int *out_count
) {
    if (page_size < 1) {
        page_size = 24;
    }
    if (total_items < 0) {
        total_items = 0;
    }
    int total_pages = (total_items == 0) ? 1 : ((total_items + page_size - 1) / page_size);
    int page = requested_page;
    if (page < 0) {
        page = 0;
    }
    if (page >= total_pages) {
        page = total_pages - 1;
    }
    int start = page * page_size;
    int rem = total_items - start;
    int count = rem <= 0 ? 0 : (rem > page_size ? page_size : rem);

    if (out_page) {
        *out_page = page;
    }
    if (out_total_pages) {
        *out_total_pages = total_pages;
    }
    if (out_start_idx) {
        *out_start_idx = start;
    }
    if (out_count) {
        *out_count = count;
    }
}

int mutara_launchpad_accumulate_scroll(
    double *accum,
    double delta,
    int64_t *last_step_us,
    int64_t now_us
) {
    if (!accum || !last_step_us) {
        return 0;
    }
    const int64_t cooldown_us = 180000;
    if (*last_step_us > 0 && now_us >= *last_step_us && (now_us - *last_step_us) < cooldown_us) {
        *accum = 0.0;
        return 0;
    }
    if ((delta > 0.0 && *accum < 0.0) || (delta < 0.0 && *accum > 0.0)) {
        *accum = 0.0;
    }
    *accum += delta;
    if (*accum >= 0.55) {
        *accum = 0.0;
        *last_step_us = now_us;
        return +1;
    }
    if (*accum <= -0.55) {
        *accum = 0.0;
        *last_step_us = now_us;
        return -1;
    }
    return 0;
}

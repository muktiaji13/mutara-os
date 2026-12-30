/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_LAUNCHPAD_CORE_H
#define MUTARA_LAUNCHPAD_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MUTARA_LP_CAT_ALL = 0,
    MUTARA_LP_CAT_SYSTEM = 1,
    MUTARA_LP_CAT_DEV = 2,
    MUTARA_LP_CAT_INTERNET = 3,
    MUTARA_LP_CAT_UTILITIES = 4,
    MUTARA_LP_CAT_MEDIA = 5,
    MUTARA_LP_CAT_COUNT = 6
} MutaraLaunchpadCategory;

const char *mutara_launchpad_category_label(MutaraLaunchpadCategory cat);
MutaraLaunchpadCategory mutara_launchpad_classify_categories(const char *xdg_categories);
bool mutara_launchpad_should_include_id(const char *desktop_id, bool should_show);
bool mutara_launchpad_entry_matches(
    const char *name,
    const char *generic_name,
    const char *keywords,
    MutaraLaunchpadCategory item_cat,
    MutaraLaunchpadCategory filter_cat,
    const char *query
);
bool mutara_launchpad_strip_exec_codes(const char *raw_exec, char *out_cmd, size_t cap);
void mutara_launchpad_paginate(
    int total_items,
    int page_size,
    int requested_page,
    int *out_page,
    int *out_total_pages,
    int *out_start_idx,
    int *out_count
);

int mutara_launchpad_accumulate_scroll(
    double *accum,
    double delta,
    int64_t *last_step_us,
    int64_t now_us
);

#ifdef __cplusplus
}
#endif

#endif

/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/launchpad_core.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_category_classification(void) {
    assert(
        mutara_launchpad_classify_categories("GTK;System;Settings;") == MUTARA_LP_CAT_SYSTEM
    );
    assert(
        mutara_launchpad_classify_categories("Qt;KDE;Development;IDE;") == MUTARA_LP_CAT_DEV
    );
    assert(
        mutara_launchpad_classify_categories("Network;WebBrowser;") == MUTARA_LP_CAT_INTERNET
    );
    assert(
        mutara_launchpad_classify_categories("AudioVideo;Audio;Player;") == MUTARA_LP_CAT_MEDIA
    );
    assert(
        mutara_launchpad_classify_categories("Utility;TextEditor;") == MUTARA_LP_CAT_UTILITIES
    );
    assert(mutara_launchpad_classify_categories("") == MUTARA_LP_CAT_UTILITIES);
    assert(mutara_launchpad_classify_categories(NULL) == MUTARA_LP_CAT_UTILITIES);
}

static void test_search_and_category_filtering(void) {
    /* Empty query + ALL category matches every visible entry */
    assert(mutara_launchpad_entry_matches(
        "Kitty",
        "Fast GPU Terminal",
        "shell;console;",
        MUTARA_LP_CAT_SYSTEM,
        MUTARA_LP_CAT_ALL,
        ""
    ));

    /* Category mismatch blocks match even if query matches */
    assert(!mutara_launchpad_entry_matches(
        "Kitty",
        "Fast GPU Terminal",
        "shell;console;",
        MUTARA_LP_CAT_SYSTEM,
        MUTARA_LP_CAT_INTERNET,
        "kit"
    ));

    /* Case-insensitive match across Name, GenericName, and Keywords */
    assert(mutara_launchpad_entry_matches(
        "Dolphin",
        "File Manager",
        "files;folders;explorer;",
        MUTARA_LP_CAT_SYSTEM,
        MUTARA_LP_CAT_SYSTEM,
        "  EXPLORER "
    ));
    assert(mutara_launchpad_entry_matches(
        "Firefox",
        "Web Browser",
        "internet;",
        MUTARA_LP_CAT_INTERNET,
        MUTARA_LP_CAT_ALL,
        "browser"
    ));
    assert(!mutara_launchpad_entry_matches(
        "Firefox",
        "Web Browser",
        "internet;",
        MUTARA_LP_CAT_INTERNET,
        MUTARA_LP_CAT_ALL,
        "blender"
    ));
}

static void test_exec_field_code_stripping(void) {
    char cmd[512];

    assert(mutara_launchpad_strip_exec_codes("/usr/bin/firefox %u", cmd, sizeof(cmd)));
    assert(strcmp(cmd, "/usr/bin/firefox") == 0);

    assert(mutara_launchpad_strip_exec_codes("dolphin --select %U %i %c %k", cmd, sizeof(cmd)));
    assert(strcmp(cmd, "dolphin --select") == 0);

    assert(mutara_launchpad_strip_exec_codes("kitty --single-instance", cmd, sizeof(cmd)));
    assert(strcmp(cmd, "kitty --single-instance") == 0);

    /* Literal %% unescapes to single % */
    assert(mutara_launchpad_strip_exec_codes("mytool --fmt 100%% %f", cmd, sizeof(cmd)));
    assert(strcmp(cmd, "mytool --fmt 100%") == 0);

    assert(!mutara_launchpad_strip_exec_codes("   %U  ", cmd, sizeof(cmd)));
    assert(!mutara_launchpad_strip_exec_codes("", cmd, sizeof(cmd)));
}

static void test_desktop_id_exclusion_and_pagination(void) {
    /* Self-recursion & hidden guard */
    assert(!mutara_launchpad_should_include_id("mutara-launchpad.desktop", true));
    assert(!mutara_launchpad_should_include_id("org.kde.dolphin.desktop", false));
    assert(mutara_launchpad_should_include_id("org.kde.dolphin.desktop", true));
    assert(mutara_launchpad_should_include_id("kitty.desktop", true));

    int page = -1, total_pages = -1, start = -1, count = -1;
    mutara_launchpad_paginate(0, 24, 0, &page, &total_pages, &start, &count);
    assert(page == 0 && total_pages == 1 && start == 0 && count == 0);

    mutara_launchpad_paginate(24, 24, 3, &page, &total_pages, &start, &count);
    assert(page == 0 && total_pages == 1 && start == 0 && count == 24);

    mutara_launchpad_paginate(25, 24, 1, &page, &total_pages, &start, &count);
    assert(page == 1 && total_pages == 2 && start == 24 && count == 1);

    mutara_launchpad_paginate(50, 24, -4, &page, &total_pages, &start, &count);
    assert(page == 0 && total_pages == 3 && start == 0 && count == 24);

    /* OS-02: Smooth 2-finger touchpad scroll accumulator with 180ms page-step cooldown */
    double accum = 0.0;
    int64_t last_us = 0;
    assert(mutara_launchpad_accumulate_scroll(&accum, 0.16, &last_us, 100000) == 0);
    assert(mutara_launchpad_accumulate_scroll(&accum, 0.16, &last_us, 120000) == 0);
    assert(mutara_launchpad_accumulate_scroll(&accum, 0.16, &last_us, 140000) == 0);
    assert(mutara_launchpad_accumulate_scroll(&accum, 0.16, &last_us, 160000) == +1);
    /* Follow-up inertia inside 180ms cooldown must NOT skip a second page */
    assert(mutara_launchpad_accumulate_scroll(&accum, 0.80, &last_us, 220000) == 0);
    /* Reverse scroll after cooldown steps -1 */
    assert(mutara_launchpad_accumulate_scroll(&accum, -0.60, &last_us, 400000) == -1);
}

int main(void) {
    test_category_classification();
    test_search_and_category_filtering();
    test_exec_field_code_stripping();
    test_desktop_id_exclusion_and_pagination();
    printf("ALL LAUNCHPAD CORE TESTS PASSED.\n");
    return 0;
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/dock_core.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_floating_dock_geometry_and_bottom_gap(void) {
    MutaraDockGeometry g;
    mutara_dock_compute_geometry(0, 0, 1366, 768, 6, 0, &g);

    assert(g.pinned_count == 6);
    assert(g.unpinned_count == 0);
    assert(g.total_count == 6);
    assert(g.divider_x == -1);
    assert(g.pill_h == MUTARA_DOCK_PILL_HEIGHT);
    /* Must float MUTARA_DOCK_BOTTOM_GAP (12px) above the bottom monitor edge, never touching y=768 */
    assert(g.pill_y == 768 - g.pill_h - MUTARA_DOCK_BOTTOM_GAP);
    assert(g.pill_y + g.pill_h == 756);
    assert(g.pill_x == (1366 - g.pill_w) / 2);

    /* Hit-testing first and last pinned slots */
    int hit0 = mutara_dock_hit_test_slot(&g, g.slot_x[0] + 10, g.pill_h * 0.5);
    int hit5 = mutara_dock_hit_test_slot(&g, g.slot_x[5] + 10, g.pill_h * 0.5);
    int miss = mutara_dock_hit_test_slot(&g, 2.0, g.pill_h * 0.5);
    assert(hit0 == 0);
    assert(hit5 == 5);
    assert(miss == -1);

    /* With 2 unpinned running apps, divider appears between slot 5 and slot 6 */
    MutaraDockGeometry g2;
    mutara_dock_compute_geometry(0, 0, 1366, 768, 6, 2, &g2);
    assert(g2.total_count == 8);
    assert(g2.divider_x > g2.slot_x[5]);
    assert(g2.slot_x[6] > g2.divider_x);
    assert(g2.pill_w > g.pill_w);
    assert(g2.pill_y + g2.pill_h == 756);
}

static void test_dockitem_parser_and_wm_class_matching(void) {
    char dpath[256];
    char did[128];
    assert(mutara_dock_parse_dockitem(
        "[PlankDockItemPreferences]\n"
        "Launcher=file:///usr/share/applications/kitty.desktop\n",
        dpath,
        sizeof(dpath),
        did,
        sizeof(did)
    ));
    assert(strcmp(dpath, "/usr/share/applications/kitty.desktop") == 0);
    assert(strcmp(did, "kitty.desktop") == 0);

    /* Reject invalid or non-file URIs */
    assert(!mutara_dock_parse_dockitem(
        "[PlankDockItemPreferences]\nLauncher=http://example.com/bad.desktop\n",
        dpath,
        sizeof(dpath),
        did,
        sizeof(did)
    ));

    /* WM_CLASS matching avoids duplicating pinned apps */
    assert(mutara_dock_matches_wm_class("kitty.desktop", "kitty", "", "kitty"));
    assert(mutara_dock_matches_wm_class(
        "org.kde.dolphin.desktop", "dolphin %u", "", "dolphin"
    ));
    assert(mutara_dock_matches_wm_class(
        "org.mutara.ControlCenter.desktop",
        "/usr/bin/mutara-control-center",
        "mutara-control-center",
        "Mutara-control-center"
    ));
    assert(!mutara_dock_matches_wm_class("kitty.desktop", "kitty", "", "firefox"));
}

static void test_intelligent_autohide_and_bottom_reveal(void) {
    MutaraDockGeometry g;
    mutara_dock_compute_geometry(0, 0, 1366, 768, 6, 0, &g);

    /* Window high above dock does not trigger autohide */
    assert(!mutara_dock_should_autohide(&g, 100, 40, 800, 500, false, false));

    /* Maximized / low window intersecting dock zone triggers autohide when not hovered */
    assert(mutara_dock_should_autohide(&g, 0, 28, 1366, 740, false, false));

    /* Minimized window or hovered dock must NOT hide */
    assert(!mutara_dock_should_autohide(&g, 0, 28, 1366, 740, true, false));
    assert(!mutara_dock_should_autohide(&g, 0, 28, 1366, 740, false, true));

    /* Touching bottom 3px edge inside horizontal dock span reveals hidden dock */
    assert(mutara_dock_pointer_in_reveal_edge(0, 0, 1366, 768, &g, 683, 767));
    assert(!mutara_dock_pointer_in_reveal_edge(0, 0, 1366, 768, &g, 683, 740));
    assert(!mutara_dock_pointer_in_reveal_edge(0, 0, 1366, 768, &g, 10, 767));
}

int main(void) {
    test_floating_dock_geometry_and_bottom_gap();
    test_dockitem_parser_and_wm_class_matching();
    test_intelligent_autohide_and_bottom_reveal();
    printf("ALL MUTARA DOCK CORE TESTS PASSED.\n");
    return 0;
}

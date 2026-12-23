/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/x11_windows.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_snapshot_cache_no_duplicate_slots(void) {
    MutaraSnapshotCache cache;
    memset(&cache, 0, sizeof(cache));

    cairo_surface_t *s1 = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);
    cairo_surface_t *s2 = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);
    cairo_surface_t *s3 = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);

    /* Store two windows into slots 0 and 1 */
    mutara_snapshot_cache_store(&cache, (Window)1001, s1);
    mutara_snapshot_cache_store(&cache, (Window)1002, s2);

    /* Prune 1001 -> slot 0 becomes None while 1002 sits in slot 1 */
    MutaraWindowItem keep[1];
    memset(keep, 0, sizeof(keep));
    keep[0].xid = (Window)1002;
    mutara_snapshot_cache_prune(&cache, keep, 1);

    /* Storing 1002 again MUST update slot 1 in-place, never duplicate into free slot 0 */
    mutara_snapshot_cache_store(&cache, (Window)1002, s3);

    int count_1002 = 0;
    for (int i = 0; i < MUTARA_SNAPSHOT_CACHE_SLOTS; i++) {
        if (cache.slots[i].xid == (Window)1002) {
            count_1002++;
        }
    }
    assert(count_1002 == 1);
    assert(mutara_snapshot_cache_lookup(&cache, (Window)1002) == s3);

    mutara_snapshot_cache_clear(&cache);
    cairo_surface_destroy(s1);
    cairo_surface_destroy(s2);
    cairo_surface_destroy(s3);
}

int main(void) {
    test_snapshot_cache_no_duplicate_slots();
    printf("ALL MUTARA-OSD X11 CACHE TESTS PASSED.\n");
    return 0;
}

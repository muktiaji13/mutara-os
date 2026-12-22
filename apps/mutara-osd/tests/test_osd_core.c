/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "../src/osd_core.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_text_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(text, fp);
    fclose(fp);
}

static void test_box_blur_uniform_and_edge(void) {
    uint32_t src[64];
    uint32_t dst[64];
    uint32_t scratch[64];

    /* Solid Slate pixels must stay unchanged across blur passes */
    for (int i = 0; i < 64; i++) {
        src[i] = 0xFF112233U;
    }
    mutara_box_blur_argb32(src, dst, scratch, 8, 8, 3, 3);
    for (int i = 0; i < 64; i++) {
        assert(dst[i] == 0xFF112233U);
    }

    /* Sharp step from dark to white must soften after 3-pass blur (including when width < radius) */
    memset(src, 0, sizeof(src));
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            src[y * 8 + x] = (x < 4) ? 0xFF000000U : 0xFFFFFFFFU;
        }
    }
    mutara_box_blur_argb32(src, dst, scratch, 8, 8, 12, 3);
    uint32_t left_r = (dst[4 * 8 + 0] >> 16) & 0xFFU;
    uint32_t mid_r = (dst[4 * 8 + 3] >> 16) & 0xFFU;
    uint32_t right_r = (dst[4 * 8 + 7] >> 16) & 0xFFU;
    assert(left_r > 0 && left_r < mid_r && mid_r < right_r && right_r < 255);
}

static void test_backlight_discovery_and_floor(void) {
    char tmpl[] = "/mnt/hdd/home/mukti/.cache/mutara-build/tmp/test_osd_bl.XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    char acpi_dir[512], amd_dir[512], intel_dir[512], found[512];
    snprintf(acpi_dir, sizeof(acpi_dir), "%s/acpi_video0", root);
    snprintf(amd_dir, sizeof(amd_dir), "%s/amdgpu_bl0", root);
    snprintf(intel_dir, sizeof(intel_dir), "%s/intel_backlight", root);
    assert(mkdir(acpi_dir, 0755) == 0);
    assert(mkdir(amd_dir, 0755) == 0);
    assert(mkdir(intel_dir, 0755) == 0);

    char p1[600], p2[600];
    snprintf(p1, sizeof(p1), "%s/brightness", acpi_dir);
    snprintf(p2, sizeof(p2), "%s/max_brightness", acpi_dir);
    write_text_file(p1, "5\n");
    write_text_file(p2, "10\n");

    snprintf(p1, sizeof(p1), "%s/brightness", amd_dir);
    snprintf(p2, sizeof(p2), "%s/max_brightness", amd_dir);
    write_text_file(p1, "128\n");
    write_text_file(p2, "255\n");

    snprintf(p1, sizeof(p1), "%s/brightness", intel_dir);
    snprintf(p2, sizeof(p2), "%s/max_brightness", intel_dir);
    write_text_file(p1, "1920\n");
    write_text_file(p2, "19200\n");

    assert(mutara_discover_backlight(root, found, sizeof(found)));
    assert(strcmp(found, intel_dir) == 0);

    int raw = 0, max_v = 0, pct = 0;
    assert(mutara_read_backlight(found, &raw, &max_v, &pct));
    assert(raw == 1920 && max_v == 19200 && pct == 10);

    /* Stepping down by 5% goes to 5% (960/19200), never darkens below 5% floor */
    int new_pct = 0;
    assert(mutara_step_backlight_pct(found, -5, MUTARA_BRIGHTNESS_MIN_PCT, &new_pct));
    assert(new_pct == 5);
    assert(mutara_step_backlight_pct(found, -5, MUTARA_BRIGHTNESS_MIN_PCT, &new_pct));
    assert(new_pct == 5);

    /* Stepping up and clamping at 100% */
    assert(mutara_write_backlight_pct(found, 130, MUTARA_BRIGHTNESS_MIN_PCT));
    assert(mutara_read_backlight(found, &raw, &max_v, &pct));
    assert(raw == 19200 && pct == 100);

    /* Clean temp tree */
    char cmd[640];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    assert(system(cmd) == 0);
}

static void test_pactl_parsers_and_positions(void) {
    int pct = -1;
    assert(mutara_parse_pactl_volume(
        "Volume: front-left: 43236 /  66% / -10,84 dB,   front-right: 43236 /  66% / -10,84 dB",
        &pct
    ));
    assert(pct == 66);

    bool muted = true;
    assert(mutara_parse_pactl_mute("Mute: no\n", &muted) && !muted);
    assert(mutara_parse_pactl_mute("Mute: yes\n", &muted) && muted);

    int x = 0, y = 0;
    mutara_compute_osd_position(0, 0, 1920, 1080, &x, &y);
    assert(x == (1920 - 256) / 2);
    assert(y == 1080 - 48 - 76);

    mutara_compute_popup_position(0, 0, 1920, 1080, true, 1840, 4, 24, 24, &x, &y);
    assert(x == 1920 - 264 - 8); /* clamped safely inside right edge */
    assert(y == 34);             /* right below top panel icon */
}

static void test_super_tap_chord_state_machine(void) {
    MutaraSuperTapState st;
    memset(&st, 0, sizeof(st));
    const int64_t max_tap_us = 450000;

    /* 1. Solo Super_L tap within 500ms fires Whisker Menu */
    mutara_super_tap_on_key_press(&st, true, 1000000);
    assert(mutara_super_tap_on_key_release(&st, true, 1120000, max_tap_us) == true);

    /* 2. Super_L + 'd' chord must NOT fire Whisker Menu */
    mutara_super_tap_on_key_press(&st, true, 2000000);
    mutara_super_tap_on_key_press(&st, false, 2040000);
    assert(mutara_super_tap_on_key_release(&st, false, 2080000, max_tap_us) == false);
    assert(mutara_super_tap_on_key_release(&st, true, 2120000, max_tap_us) == false);

    /* 3. Super_L + mouse button press must NOT fire Whisker Menu */
    mutara_super_tap_on_key_press(&st, true, 3000000);
    mutara_super_tap_on_button_press(&st);
    assert(mutara_super_tap_on_key_release(&st, true, 3100000, max_tap_us) == false);

    /* 4. Holding Super_L longer than max_tap_us (e.g. 600ms) must NOT fire */
    mutara_super_tap_on_key_press(&st, true, 4000000);
    assert(mutara_super_tap_on_key_release(&st, true, 4600000, max_tap_us) == false);

    /* 5. Swallowed Super_L release after a grabbed chord must not block the very next solo tap */
    mutara_super_tap_on_key_press(&st, true, 5000000);
    mutara_super_tap_on_key_press(&st, false, 5030000);
    mutara_super_tap_on_key_press(&st, true, 5400000);
    assert(mutara_super_tap_on_key_release(&st, true, 5480000, max_tap_us) == true);
}

static void test_frosted_glass_enhance(void) {
    uint32_t pix[3] = {
        0xFF0E1117U, /* Dark chat background */
        0xFF38424EU, /* Softened dark UI border/text detail */
        0xFFFFFFFFU  /* Pure white backdrop */
    };
    mutara_frosted_glass_enhance_argb32(pix, 3, 1);

    for (int i = 0; i < 3; i++) {
        assert(((pix[i] >> 24) & 0xFFU) == 0xFFU);
    }
    int bg_g = (int)((pix[0] >> 8) & 0xFFU);
    int fg_g = (int)((pix[1] >> 8) & 0xFFU);
    assert(fg_g - bg_g > 35);

    int wr = (int)((pix[2] >> 16) & 0xFFU);
    int wg = (int)((pix[2] >> 8) & 0xFFU);
    int wb = (int)(pix[2] & 0xFFU);
    assert(wr <= 205 && wg <= 205 && wb <= 205);
}

int main(void) {
    test_box_blur_uniform_and_edge();
    test_backlight_discovery_and_floor();
    test_pactl_parsers_and_positions();
    test_super_tap_chord_state_machine();
    test_frosted_glass_enhance();
    printf("ALL MUTARA-OSD CORE TESTS PASSED.\n");
    return 0;
}

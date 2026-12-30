/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "osd_core.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int clamp_int(int val, int lo, int hi) {
    if (val < lo) {
        return lo;
    }
    if (val > hi) {
        return hi;
    }
    return val;
}

static bool read_int_file(const char *path, int *out_val) {
    FILE *fp = fopen(path, "re");
    if (!fp) {
        return false;
    }
    char buf[64];
    if (!fgets(buf, sizeof(buf), fp)) {
        fclose(fp);
        return false;
    }
    fclose(fp);

    errno = 0;
    char *end = NULL;
    long parsed = strtol(buf, &end, 10);
    if (errno != 0 || end == buf) {
        return false;
    }
    if (parsed < 0 || parsed > INT_MAX) {
        return false;
    }
    *out_val = (int)parsed;
    return true;
}

static bool join_path(char *out, size_t cap, const char *dir, const char *leaf) {
    int n = snprintf(out, cap, "%s/%s", dir, leaf);
    return n > 0 && (size_t)n < cap;
}

void mutara_box_blur_argb32(
    const uint32_t *src,
    uint32_t *dst,
    uint32_t *scratch,
    int width,
    int height,
    int radius,
    int passes
) {
    if (!src || !dst || width <= 0 || height <= 0) {
        return;
    }
    size_t count = (size_t)width * (size_t)height;
    if (radius <= 0 || passes <= 0 || !scratch) {
        if (src != dst) {
            memcpy(dst, src, count * sizeof(uint32_t));
        }
        return;
    }

    int win = 2 * radius + 1;
    int half = win / 2;

    for (int pass = 0; pass < passes; pass++) {
        const uint32_t *cur = (pass == 0) ? src : dst;

        /* Horizontal separable sliding-window pass: cur -> scratch */
        for (int y = 0; y < height; y++) {
            const uint32_t *row_in = cur + (size_t)y * (size_t)width;
            uint32_t *row_out = scratch + (size_t)y * (size_t)width;
            uint32_t sa = 0, sr = 0, sg = 0, sb = 0;

            for (int k = -radius; k <= radius; k++) {
                uint32_t px = row_in[clamp_int(k, 0, width - 1)];
                sa += (px >> 24) & 0xFFU;
                sr += (px >> 16) & 0xFFU;
                sg += (px >> 8) & 0xFFU;
                sb += px & 0xFFU;
            }

            for (int x = 0; x < width; x++) {
                uint32_t a = (sa + (uint32_t)half) / (uint32_t)win;
                uint32_t r = (sr + (uint32_t)half) / (uint32_t)win;
                uint32_t g = (sg + (uint32_t)half) / (uint32_t)win;
                uint32_t b = (sb + (uint32_t)half) / (uint32_t)win;
                row_out[x] = (a << 24) | (r << 16) | (g << 8) | b;

                uint32_t px_add = row_in[clamp_int(x + radius + 1, 0, width - 1)];
                uint32_t px_rem = row_in[clamp_int(x - radius, 0, width - 1)];
                sa += ((px_add >> 24) & 0xFFU) - ((px_rem >> 24) & 0xFFU);
                sr += ((px_add >> 16) & 0xFFU) - ((px_rem >> 16) & 0xFFU);
                sg += ((px_add >> 8) & 0xFFU) - ((px_rem >> 8) & 0xFFU);
                sb += (px_add & 0xFFU) - (px_rem & 0xFFU);
            }
        }

        /* Vertical separable sliding-window pass: scratch -> dst */
        for (int x = 0; x < width; x++) {
            uint32_t sa = 0, sr = 0, sg = 0, sb = 0;

            for (int k = -radius; k <= radius; k++) {
                int cy = clamp_int(k, 0, height - 1);
                uint32_t px = scratch[(size_t)cy * (size_t)width + (size_t)x];
                sa += (px >> 24) & 0xFFU;
                sr += (px >> 16) & 0xFFU;
                sg += (px >> 8) & 0xFFU;
                sb += px & 0xFFU;
            }

            for (int y = 0; y < height; y++) {
                uint32_t a = (sa + (uint32_t)half) / (uint32_t)win;
                uint32_t r = (sr + (uint32_t)half) / (uint32_t)win;
                uint32_t g = (sg + (uint32_t)half) / (uint32_t)win;
                uint32_t b = (sb + (uint32_t)half) / (uint32_t)win;
                dst[(size_t)y * (size_t)width + (size_t)x] =
                    (a << 24) | (r << 16) | (g << 8) | b;

                int y_add = clamp_int(y + radius + 1, 0, height - 1);
                int y_rem = clamp_int(y - radius, 0, height - 1);
                uint32_t px_add = scratch[(size_t)y_add * (size_t)width + (size_t)x];
                uint32_t px_rem = scratch[(size_t)y_rem * (size_t)width + (size_t)x];
                sa += ((px_add >> 24) & 0xFFU) - ((px_rem >> 24) & 0xFFU);
                sr += ((px_add >> 16) & 0xFFU) - ((px_rem >> 16) & 0xFFU);
                sg += ((px_add >> 8) & 0xFFU) - ((px_rem >> 8) & 0xFFU);
                sb += (px_add & 0xFFU) - (px_rem & 0xFFU);
            }
        }
    }
}

void mutara_frosted_glass_enhance_argb32(uint32_t *buf, int width, int height) {
    if (!buf || width <= 0 || height <= 0) {
        return;
    }
    size_t count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < count; i++) {
        uint32_t px = buf[i];
        int r = (int)((px >> 16) & 0xFFU);
        int g = (int)((px >> 8) & 0xFFU);
        int b = (int)(px & 0xFFU);

        int nr = clamp_int(((r - 12) * 3) / 2 + 10, 0, 205);
        int ng = clamp_int(((g - 12) * 3) / 2 + 15, 0, 205);
        int nb = clamp_int(((b - 12) * 3) / 2 + 24, 0, 205);
        buf[i] = 0xFF000000U | ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
    }
}

bool mutara_discover_backlight(const char *sysfs_base, char *out_dir, size_t out_cap) {
    if (!out_dir || out_cap == 0) {
        return false;
    }
    out_dir[0] = '\0';

    if (!sysfs_base) {
        const char *override_dir = getenv("MUTARA_BACKLIGHT_DIR");
        if (override_dir && override_dir[0] != '\0') {
            int max_v = 0;
            if (mutara_read_backlight(override_dir, NULL, &max_v, NULL) && max_v > 0) {
                int n = snprintf(out_dir, out_cap, "%s", override_dir);
                return n > 0 && (size_t)n < out_cap;
            }
        }
    }

    const char *base = (sysfs_base && sysfs_base[0] != '\0')
                           ? sysfs_base
                           : "/sys/class/backlight";
    DIR *dp = opendir(base);
    if (!dp) {
        return false;
    }

    char best_dir[PATH_MAX];
    best_dir[0] = '\0';
    int best_tier = -1;
    int best_max = -1;

    struct dirent *ent = NULL;
    while ((ent = readdir(dp)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        char cand[PATH_MAX];
        if (!join_path(cand, sizeof(cand), base, ent->d_name)) {
            continue;
        }
        int raw = 0, max_v = 0;
        if (!mutara_read_backlight(cand, &raw, &max_v, NULL) || max_v <= 0) {
            continue;
        }
        int tier = 1;
        if (strcmp(ent->d_name, "intel_backlight") == 0) {
            tier = 3;
        } else if (strncmp(ent->d_name, "amdgpu_bl", 9) == 0) {
            tier = 2;
        }
        if (tier > best_tier || (tier == best_tier && max_v > best_max)) {
            best_tier = tier;
            best_max = max_v;
            snprintf(best_dir, sizeof(best_dir), "%s", cand);
        }
    }
    closedir(dp);

    if (best_tier < 0 || best_dir[0] == '\0') {
        return false;
    }
    int n = snprintf(out_dir, out_cap, "%s", best_dir);
    return n > 0 && (size_t)n < out_cap;
}

bool mutara_read_backlight(const char *dir, int *out_raw, int *out_max, int *out_pct) {
    if (!dir || dir[0] == '\0') {
        return false;
    }
    char path_cur[PATH_MAX];
    char path_max[PATH_MAX];
    if (!join_path(path_cur, sizeof(path_cur), dir, "brightness") ||
        !join_path(path_max, sizeof(path_max), dir, "max_brightness")) {
        return false;
    }
    int raw = 0, max_v = 0;
    if (!read_int_file(path_cur, &raw) || !read_int_file(path_max, &max_v) || max_v <= 0) {
        return false;
    }
    if (raw > max_v) {
        raw = max_v;
    }
    int pct = (int)(((long long)raw * 100LL + (long long)(max_v / 2)) / (long long)max_v);
    pct = clamp_int(pct, 0, 100);
    if (out_raw) {
        *out_raw = raw;
    }
    if (out_max) {
        *out_max = max_v;
    }
    if (out_pct) {
        *out_pct = pct;
    }
    return true;
}

bool mutara_write_backlight_pct(const char *dir, int target_pct, int min_pct_floor) {
    int max_v = 0;
    if (!mutara_read_backlight(dir, NULL, &max_v, NULL) || max_v <= 0) {
        return false;
    }
    int floor_clamped = clamp_int(min_pct_floor, 0, 100);
    int pct = clamp_int(target_pct, floor_clamped, 100);
    int raw = (int)(((long long)pct * (long long)max_v + 50LL) / 100LL);
    if (pct > 0 && raw < 1) {
        raw = 1;
    }
    raw = clamp_int(raw, 0, max_v);

    char path_cur[PATH_MAX];
    if (!join_path(path_cur, sizeof(path_cur), dir, "brightness")) {
        return false;
    }
    int fd = open(path_cur, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    char buf[32];
    int len = snprintf(buf, sizeof(buf), "%d\n", raw);
    if (len <= 0) {
        close(fd);
        return false;
    }
    ssize_t written = write(fd, buf, (size_t)len);
    int saved_errno = errno;
    close(fd);
    errno = saved_errno;
    return written == (ssize_t)len;
}

bool mutara_step_backlight_pct(
    const char *dir,
    int delta_pct,
    int min_pct_floor,
    int *out_new_pct
) {
    int cur_pct = 0;
    if (!mutara_read_backlight(dir, NULL, NULL, &cur_pct)) {
        return false;
    }
    int floor_clamped = clamp_int(min_pct_floor, 0, 100);
    int target = clamp_int(cur_pct + delta_pct, floor_clamped, 100);
    if (!mutara_write_backlight_pct(dir, target, floor_clamped)) {
        return false;
    }
    if (out_new_pct) {
        mutara_read_backlight(dir, NULL, NULL, out_new_pct);
    }
    return true;
}

bool mutara_parse_pactl_volume(const char *stdout_text, int *out_pct) {
    if (!stdout_text || !out_pct) {
        return false;
    }
    const char *p = stdout_text;
    while ((p = strchr(p, '/')) != NULL) {
        p++;
        while (*p && isspace((unsigned char)*p)) {
            p++;
        }
        if (isdigit((unsigned char)*p)) {
            errno = 0;
            char *end = NULL;
            long v = strtol(p, &end, 10);
            if (errno == 0 && end != p && *end == '%') {
                *out_pct = clamp_int((int)v, 0, 150);
                return true;
            }
        }
    }
    return false;
}

bool mutara_parse_pactl_mute(const char *stdout_text, bool *out_muted) {
    if (!stdout_text || !out_muted) {
        return false;
    }
    const char *m = strstr(stdout_text, "Mute:");
    if (!m) {
        return false;
    }
    m += 5;
    while (*m && isspace((unsigned char)*m)) {
        m++;
    }
    if (strncmp(m, "yes", 3) == 0) {
        *out_muted = true;
        return true;
    }
    if (strncmp(m, "no", 2) == 0) {
        *out_muted = false;
        return true;
    }
    return false;
}

void mutara_compute_osd_position(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    int *out_x,
    int *out_y
) {
    int x = mon_x + (mon_w - MUTARA_OSD_WIDTH) / 2;
    int y = mon_y + mon_h - MUTARA_OSD_HEIGHT - MUTARA_OSD_BOTTOM_MARGIN;
    x = clamp_int(x, mon_x + 8, mon_x + mon_w - MUTARA_OSD_WIDTH - 8);
    y = clamp_int(y, mon_y + 8, mon_y + mon_h - MUTARA_OSD_HEIGHT - 8);
    if (out_x) {
        *out_x = x;
    }
    if (out_y) {
        *out_y = y;
    }
}

void mutara_compute_popup_position(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    bool has_icon_rect,
    int icon_x,
    int icon_y,
    int icon_w,
    int icon_h,
    int *out_x,
    int *out_y
) {
    int x = 0;
    int y = 0;
    if (has_icon_rect) {
        x = icon_x + icon_w / 2 - MUTARA_POPUP_WIDTH / 2;
        if (icon_y < mon_y + mon_h / 2) {
            y = icon_y + icon_h + 6;
        } else {
            y = icon_y - MUTARA_POPUP_HEIGHT - 6;
        }
    } else {
        x = mon_x + mon_w - MUTARA_POPUP_WIDTH - 16;
        y = mon_y + 40;
    }
    x = clamp_int(x, mon_x + 8, mon_x + mon_w - MUTARA_POPUP_WIDTH - 8);
    y = clamp_int(y, mon_y + 8, mon_y + mon_h - MUTARA_POPUP_HEIGHT - 8);
    if (out_x) {
        *out_x = x;
    }
    if (out_y) {
        *out_y = y;
    }
}

void mutara_super_tap_on_key_press(
    MutaraSuperTapState *st,
    bool is_super_l,
    int64_t now_us
) {
    if (!st) {
        return;
    }
    if (is_super_l) {
        /* Any non-repeat Super_L press starts a fresh tap even if an active grab swallowed a prior release. */
        st->super_down = true;
        st->chorded = false;
        st->press_time_us = now_us;
    } else if (st->super_down) {
        st->chorded = true;
    }
}

void mutara_super_tap_on_button_press(MutaraSuperTapState *st) {
    if (st && st->super_down) {
        st->chorded = true;
    }
}

bool mutara_super_tap_on_key_release(
    MutaraSuperTapState *st,
    bool is_super_l,
    int64_t now_us,
    int64_t max_tap_us
) {
    if (!st || !is_super_l) {
        return false;
    }
    bool fire = st->super_down && !st->chorded && (now_us >= st->press_time_us) &&
                ((now_us - st->press_time_us) <= max_tap_us);
    st->super_down = false;
    st->chorded = false;
    return fire;
}

void mutara_swipe_begin(MutaraSwipeTracker *tr, int fingers) {
    if (!tr) {
        return;
    }
    memset(tr, 0, sizeof(*tr));
    tr->active = true;
    tr->fingers = fingers;
}

MutaraSwipeAction mutara_swipe_update(
    MutaraSwipeTracker *tr,
    int fingers,
    double dx_unaccel,
    double dy_unaccel
) {
    if (!tr || !tr->active || tr->fired || fingers != 3 || tr->fingers != 3) {
        return MUTARA_SWIPE_NONE;
    }
    tr->sum_dx += dx_unaccel;
    tr->sum_dy += dy_unaccel;

    double dist = hypot(tr->sum_dx, tr->sum_dy);
    if (dist < MUTARA_SWIPE_THRESHOLD) {
        return MUTARA_SWIPE_NONE;
    }

    double ax = fabs(tr->sum_dx);
    double ay = fabs(tr->sum_dy);
    if (ax >= ay * MUTARA_SWIPE_AXIS_RATIO && ax > ay) {
        tr->fired = true;
        return (tr->sum_dx > 0.0) ? MUTARA_SWIPE_WS_NEXT : MUTARA_SWIPE_WS_PREV;
    }
    if (ay >= ax * MUTARA_SWIPE_AXIS_RATIO && ay > ax) {
        tr->fired = true;
        return (tr->sum_dy < 0.0) ? MUTARA_SWIPE_OVERVIEW_OPEN : MUTARA_SWIPE_DOWN;
    }
    return MUTARA_SWIPE_NONE;
}

void mutara_swipe_end(MutaraSwipeTracker *tr, bool cancelled) {
    (void)cancelled;
    if (!tr) {
        return;
    }
    memset(tr, 0, sizeof(*tr));
}

bool mutara_swipe_debounce_allow(int64_t *last_fire_us, int64_t now_us, int64_t cooldown_us) {
    if (!last_fire_us) {
        return true;
    }
    if (*last_fire_us > 0 && now_us >= *last_fire_us && (now_us - *last_fire_us) < cooldown_us) {
        return false;
    }
    *last_fire_us = now_us;
    return true;
}

int mutara_workspace_cycle(int current_ws, int ws_count, int step) {
    if (ws_count <= 0) {
        return 0;
    }
    int cur = ((current_ws % ws_count) + ws_count) % ws_count;
    int off = ((step % ws_count) + ws_count) % ws_count;
    return (cur + off) % ws_count;
}

void mutara_ws_history_init(MutaraWorkspaceHistory *hist, int initial_ws) {
    if (!hist) {
        return;
    }
    int ws = (initial_ws < 0) ? 0 : initial_ws;
    hist->current_ws = ws;
    hist->previous_ws = ws;
    hist->initialized = true;
}

void mutara_ws_history_on_change(MutaraWorkspaceHistory *hist, int new_ws) {
    if (!hist) {
        return;
    }
    int ws = (new_ws < 0) ? 0 : new_ws;
    if (!hist->initialized) {
        mutara_ws_history_init(hist, ws);
        return;
    }
    if (ws != hist->current_ws) {
        hist->previous_ws = hist->current_ws;
        hist->current_ws = ws;
    }
}

int mutara_ws_history_toggle_target(const MutaraWorkspaceHistory *hist) {
    if (!hist || !hist->initialized) {
        return 0;
    }
    return hist->previous_ws;
}

bool mutara_switcher_window_eligible(
    uint32_t win_desktop,
    uint32_t current_ws,
    bool is_special_type,
    bool skip_taskbar,
    bool skip_pager
) {
    if (is_special_type || skip_taskbar || skip_pager) {
        return false;
    }
    return win_desktop == current_ws || win_desktop == 0xFFFFFFFFU;
}

bool mutara_should_lock_on_sleep(bool going_to_sleep, bool preview_mode) {
    return going_to_sleep && !preview_mode;
}

bool mutara_lock_shield_allow_key_dismiss(bool session_unlocked) {
    return session_unlocked;
}

bool mutara_lock_shield_should_dismiss_on_wake(bool going_to_sleep, bool shield_active) {
    return !going_to_sleep && shield_active;
}

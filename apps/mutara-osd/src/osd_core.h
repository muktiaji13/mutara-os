/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_OSD_CORE_H
#define MUTARA_OSD_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUTARA_OSD_WIDTH 256
#define MUTARA_OSD_HEIGHT 48
#define MUTARA_OSD_BOTTOM_MARGIN 76
#define MUTARA_OSD_RADIUS 14

#define MUTARA_POPUP_WIDTH 264
#define MUTARA_POPUP_HEIGHT 68
#define MUTARA_POPUP_RADIUS 14

#define MUTARA_BRIGHTNESS_MIN_PCT 5
#define MUTARA_BRIGHTNESS_STEP_PCT 5

#define MUTARA_SWIPE_THRESHOLD 32.0
#define MUTARA_SWIPE_AXIS_RATIO 1.25

typedef enum {
    MUTARA_SWIPE_NONE = 0,
    MUTARA_SWIPE_WS_NEXT = 1,
    MUTARA_SWIPE_WS_PREV = 2,
    MUTARA_SWIPE_OVERVIEW_OPEN = 3,
    MUTARA_SWIPE_DOWN = 4
} MutaraSwipeAction;

typedef struct {
    bool active;
    bool fired;
    int fingers;
    double sum_dx;
    double sum_dy;
} MutaraSwipeTracker;

typedef struct {
    int current_ws;
    int previous_ws;
    bool initialized;
} MutaraWorkspaceHistory;

typedef struct {
    bool super_down;
    bool chorded;
    int64_t press_time_us;
} MutaraSuperTapState;

void mutara_swipe_begin(MutaraSwipeTracker *tr, int fingers);
MutaraSwipeAction mutara_swipe_update(
    MutaraSwipeTracker *tr,
    int fingers,
    double dx_unaccel,
    double dy_unaccel
);
void mutara_swipe_end(MutaraSwipeTracker *tr, bool cancelled);
bool mutara_swipe_debounce_allow(int64_t *last_fire_us, int64_t now_us, int64_t cooldown_us);

int mutara_workspace_cycle(int current_ws, int ws_count, int step);
void mutara_ws_history_init(MutaraWorkspaceHistory *hist, int initial_ws);
void mutara_ws_history_on_change(MutaraWorkspaceHistory *hist, int new_ws);
int mutara_ws_history_toggle_target(const MutaraWorkspaceHistory *hist);

bool mutara_switcher_window_eligible(
    uint32_t win_desktop,
    uint32_t current_ws,
    bool is_special_type,
    bool skip_taskbar,
    bool skip_pager
);

void mutara_super_tap_on_key_press(
    MutaraSuperTapState *st,
    bool is_super_l,
    int64_t now_us
);
void mutara_super_tap_on_button_press(MutaraSuperTapState *st);
bool mutara_super_tap_on_key_release(
    MutaraSuperTapState *st,
    bool is_super_l,
    int64_t now_us,
    int64_t max_tap_us
);

void mutara_box_blur_argb32(
    const uint32_t *src,
    uint32_t *dst,
    uint32_t *scratch,
    int width,
    int height,
    int radius,
    int passes
);
void mutara_frosted_glass_enhance_argb32(uint32_t *buf, int width, int height);

bool mutara_discover_backlight(const char *sysfs_base, char *out_dir, size_t out_cap);
bool mutara_read_backlight(const char *dir, int *out_raw, int *out_max, int *out_pct);
bool mutara_write_backlight_pct(const char *dir, int target_pct, int min_pct_floor);
bool mutara_step_backlight_pct(
    const char *dir,
    int delta_pct,
    int min_pct_floor,
    int *out_new_pct
);

bool mutara_parse_pactl_volume(const char *stdout_text, int *out_pct);
bool mutara_parse_pactl_mute(const char *stdout_text, bool *out_muted);

void mutara_compute_osd_position(
    int mon_x,
    int mon_y,
    int mon_w,
    int mon_h,
    int *out_x,
    int *out_y
);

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
);

bool mutara_should_lock_on_sleep(bool going_to_sleep, bool preview_mode);
bool mutara_lock_shield_allow_key_dismiss(bool session_unlocked);
bool mutara_lock_shield_should_dismiss_on_wake(bool going_to_sleep, bool shield_active);

#ifdef __cplusplus
}
#endif

#endif

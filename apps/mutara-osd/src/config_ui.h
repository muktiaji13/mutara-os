/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUTARA_CONFIG_UI_H
#define MUTARA_CONFIG_UI_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MUTARA_STYLE_SOLID = 0,
    MUTARA_STYLE_GLASS = 1
} MutaraVisualStyle;

typedef enum {
    MUTARA_SWITCHER_COMPACT = 0,
    MUTARA_SWITCHER_LIVE_PREVIEW = 1
} MutaraSwitcherMode;

typedef enum {
    MUTARA_LAYOUT_MUTARA_TOP = 0,
    MUTARA_LAYOUT_MACOS_DOCK = 1
} MutaraDesktopLayout;

typedef struct {
    MutaraVisualStyle visual_style;
    MutaraSwitcherMode switcher_mode;
    bool touchpad_gestures;
    MutaraDesktopLayout desktop_layout;
} MutaraDesktopUiConfig;

typedef struct {
    MutaraVisualStyle style;
    MutaraSwitcherMode switcher_mode;
    bool touchpad_gestures;
    MutaraDesktopLayout desktop_layout;
    bool needs_compositing;
    bool ram_saver_active;
} MutaraEffectiveDesktopUi;

MutaraDesktopUiConfig mutara_desktop_ui_default(void);
void mutara_desktop_ui_parse_text(const char *text, MutaraDesktopUiConfig *out_cfg);
bool mutara_desktop_ui_load_file(const char *path, MutaraDesktopUiConfig *out_cfg);
bool mutara_desktop_ui_save_file_atomic(const char *path, const MutaraDesktopUiConfig *cfg);
bool mutara_desktop_ui_is_macos_pack_ready_at(
    const char *stamp_path,
    const char *plank_path
);
bool mutara_desktop_ui_is_plank_installed(void);
MutaraEffectiveDesktopUi mutara_desktop_ui_resolve_effective_with_plank(
    const MutaraDesktopUiConfig *cfg,
    const char *active_profile,
    bool plank_installed
);
MutaraEffectiveDesktopUi mutara_desktop_ui_resolve_effective(
    const MutaraDesktopUiConfig *cfg,
    const char *active_profile
);

bool mutara_desktop_ui_default_path(char *out, size_t cap);
bool mutara_active_profile_default_path(char *out, size_t cap);
MutaraEffectiveDesktopUi mutara_desktop_ui_load_effective(MutaraDesktopUiConfig *out_raw);

#ifdef __cplusplus
}
#endif

#endif

/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "config_ui.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void trim_ascii_inplace(char *s) {
    if (!s) {
        return;
    }
    char *start = s;
    while (*start && isspace((unsigned char)*start)) {
        start++;
    }
    size_t len = strlen(start);
    while (len > 0 && isspace((unsigned char)start[len - 1])) {
        start[--len] = '\0';
    }
    if (start != s) {
        memmove(s, start, len + 1);
    }
}

static void ascii_lower_copy(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) {
        return;
    }
    size_t i = 0;
    if (src) {
        for (; src[i] && i + 1 < cap; i++) {
            dst[i] = (char)tolower((unsigned char)src[i]);
        }
    }
    dst[i] = '\0';
}

static bool mkdir_p_parents(const char *file_path) {
    char buf[PATH_MAX];
    int n = snprintf(buf, sizeof(buf), "%s", file_path);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return false;
    }
    char *last_slash = strrchr(buf, '/');
    if (!last_slash || last_slash == buf) {
        return true;
    }
    *last_slash = '\0';
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) {
                return false;
            }
            *p = '/';
        }
    }
    return mkdir(buf, 0755) == 0 || errno == EEXIST;
}

static bool read_regular_text_bounded(const char *path, char *buf, size_t cap) {
    if (!path || path[0] == '\0' || !buf || cap < 2) {
        return false;
    }
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return false;
    }
    size_t total = 0;
    while (total + 1 < cap) {
        ssize_t r = read(fd, buf + total, cap - 1 - total);
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            close(fd);
            return false;
        }
        if (r == 0) {
            break;
        }
        total += (size_t)r;
    }
    close(fd);
    buf[total] = '\0';
    return true;
}

MutaraDesktopUiConfig mutara_desktop_ui_default(void) {
    MutaraDesktopUiConfig cfg;
    cfg.visual_style = MUTARA_STYLE_SOLID;
    cfg.switcher_mode = MUTARA_SWITCHER_COMPACT;
    cfg.touchpad_gestures = true;
    cfg.desktop_layout = MUTARA_LAYOUT_MUTARA_TOP;
    return cfg;
}

void mutara_desktop_ui_parse_text(const char *text, MutaraDesktopUiConfig *out_cfg) {
    if (!out_cfg) {
        return;
    }
    *out_cfg = mutara_desktop_ui_default();
    if (!text || text[0] == '\0') {
        return;
    }

    char line[512];
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= sizeof(line)) {
            len = sizeof(line) - 1;
        }
        memcpy(line, p, len);
        line[len] = '\0';
        p = nl ? (nl + 1) : (p + len);

        trim_ascii_inplace(line);
        if (line[0] == '\0' || line[0] == '#' || line[0] == ';') {
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char key[512], val[512], key_l[512], val_l[512];
        snprintf(key, sizeof(key), "%s", line);
        snprintf(val, sizeof(val), "%s", eq + 1);
        trim_ascii_inplace(key);
        trim_ascii_inplace(val);
        ascii_lower_copy(key_l, sizeof(key_l), key);
        ascii_lower_copy(val_l, sizeof(val_l), val);

        if (strcmp(key_l, "visual_style") == 0) {
            if (strcmp(val_l, "glass") == 0) {
                out_cfg->visual_style = MUTARA_STYLE_GLASS;
            } else if (strcmp(val_l, "solid") == 0) {
                out_cfg->visual_style = MUTARA_STYLE_SOLID;
            }
        } else if (strcmp(key_l, "switcher_mode") == 0) {
            if (strcmp(val_l, "live_preview") == 0) {
                out_cfg->switcher_mode = MUTARA_SWITCHER_LIVE_PREVIEW;
            } else if (strcmp(val_l, "compact") == 0) {
                out_cfg->switcher_mode = MUTARA_SWITCHER_COMPACT;
            }
        } else if (strcmp(key_l, "touchpad_gestures") == 0) {
            if (strcmp(val_l, "false") == 0 || strcmp(val_l, "0") == 0 ||
                strcmp(val_l, "no") == 0) {
                out_cfg->touchpad_gestures = false;
            } else if (strcmp(val_l, "true") == 0 || strcmp(val_l, "1") == 0 ||
                       strcmp(val_l, "yes") == 0) {
                out_cfg->touchpad_gestures = true;
            }
        } else if (strcmp(key_l, "desktop_layout") == 0) {
            if (strcmp(val_l, "macos_dock") == 0) {
                out_cfg->desktop_layout = MUTARA_LAYOUT_MACOS_DOCK;
            } else if (strcmp(val_l, "mutara_top") == 0) {
                out_cfg->desktop_layout = MUTARA_LAYOUT_MUTARA_TOP;
            }
        }
    }
}

bool mutara_desktop_ui_load_file(const char *path, MutaraDesktopUiConfig *out_cfg) {
    if (!out_cfg) {
        return false;
    }
    *out_cfg = mutara_desktop_ui_default();
    char raw[8192];
    if (!read_regular_text_bounded(path, raw, sizeof(raw))) {
        return false;
    }
    mutara_desktop_ui_parse_text(raw, out_cfg);
    return true;
}

bool mutara_desktop_ui_save_file_atomic(const char *path, const MutaraDesktopUiConfig *cfg) {
    if (!path || path[0] == '\0' || !cfg) {
        return false;
    }
    struct stat st;
    if (lstat(path, &st) == 0 && S_ISLNK(st.st_mode)) {
        return false;
    }
    if (!mkdir_p_parents(path)) {
        return false;
    }

    char tmp_path[PATH_MAX];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", path, (long)getpid());
    if (n <= 0 || (size_t)n >= sizeof(tmp_path)) {
        return false;
    }

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) {
        return false;
    }

    char body[512];
    int blen = snprintf(
        body,
        sizeof(body),
        "# MutaraOS Desktop Appearance & Multitasking Config\n"
        "visual_style=%s\n"
        "switcher_mode=%s\n"
        "touchpad_gestures=%s\n"
        "desktop_layout=%s\n",
        (cfg->visual_style == MUTARA_STYLE_GLASS) ? "glass" : "solid",
        (cfg->switcher_mode == MUTARA_SWITCHER_LIVE_PREVIEW) ? "live_preview" : "compact",
        cfg->touchpad_gestures ? "true" : "false",
        (cfg->desktop_layout == MUTARA_LAYOUT_MACOS_DOCK) ? "macos_dock" : "mutara_top"
    );
    if (blen <= 0 || (size_t)blen >= sizeof(body)) {
        close(fd);
        unlink(tmp_path);
        return false;
    }

    size_t off = 0;
    while (off < (size_t)blen) {
        ssize_t w = write(fd, body + off, (size_t)blen - off);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            close(fd);
            unlink(tmp_path);
            return false;
        }
        off += (size_t)w;
    }
    (void)fsync(fd);
    close(fd);

    if (lstat(path, &st) == 0 && S_ISLNK(st.st_mode)) {
        unlink(tmp_path);
        return false;
    }
    if (rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        return false;
    }
    return true;
}

bool mutara_desktop_ui_is_macos_pack_ready_at(
    const char *stamp_path,
    const char *plank_path
) {
    if (stamp_path && stamp_path[0] != '\0' && access(stamp_path, F_OK) == 0) {
        return true;
    }
    if (plank_path && plank_path[0] != '\0' && access(plank_path, X_OK) == 0) {
        return true;
    }
    return false;
}

bool mutara_desktop_ui_is_plank_installed(void) {
    const char *ov = getenv("MUTARA_MACOS_PACK_INSTALLED");
    if (ov && ov[0] != '\0') {
        if (strcmp(ov, "1") == 0 || strcmp(ov, "true") == 0 || strcmp(ov, "yes") == 0) {
            return true;
        }
        if (strcmp(ov, "0") == 0 || strcmp(ov, "false") == 0 || strcmp(ov, "no") == 0) {
            return false;
        }
    }
    const char *stamp_ov = getenv("MUTARA_MACOS_STAMP_PATH");
    const char *stamp_p = (stamp_ov && stamp_ov[0] != '\0')
                              ? stamp_ov
                              : "/var/lib/mutara/themes/macos-glass.stamp";
    const char *plank_ov = getenv("MUTARA_PLANK_BIN");
    const char *plank_p = (plank_ov && plank_ov[0] != '\0') ? plank_ov : "/usr/bin/plank";
    return mutara_desktop_ui_is_macos_pack_ready_at(stamp_p, plank_p);
}

MutaraEffectiveDesktopUi mutara_desktop_ui_resolve_effective_with_plank(
    const MutaraDesktopUiConfig *cfg,
    const char *active_profile,
    bool plank_installed
) {
    MutaraDesktopUiConfig base = cfg ? *cfg : mutara_desktop_ui_default();
    MutaraEffectiveDesktopUi eff;
    memset(&eff, 0, sizeof(eff));

    char prof_clean[64] = {0};
    if (active_profile) {
        snprintf(prof_clean, sizeof(prof_clean), "%s", active_profile);
        trim_ascii_inplace(prof_clean);
        ascii_lower_copy(prof_clean, sizeof(prof_clean), prof_clean);
    }
    bool ram_saver = strcmp(prof_clean, "ram-saver") == 0;

    eff.ram_saver_active = ram_saver;
    eff.touchpad_gestures = base.touchpad_gestures;
    eff.desktop_layout =
        (base.desktop_layout == MUTARA_LAYOUT_MACOS_DOCK && plank_installed)
            ? MUTARA_LAYOUT_MACOS_DOCK
            : MUTARA_LAYOUT_MUTARA_TOP;
    if (ram_saver) {
        eff.style = MUTARA_STYLE_SOLID;
        eff.switcher_mode = MUTARA_SWITCHER_COMPACT;
        eff.needs_compositing = false;
    } else {
        eff.style = base.visual_style;
        eff.switcher_mode = base.switcher_mode;
        eff.needs_compositing =
            (eff.style == MUTARA_STYLE_GLASS) ||
            (eff.switcher_mode == MUTARA_SWITCHER_LIVE_PREVIEW);
    }
    return eff;
}

MutaraEffectiveDesktopUi mutara_desktop_ui_resolve_effective(
    const MutaraDesktopUiConfig *cfg,
    const char *active_profile
) {
    return mutara_desktop_ui_resolve_effective_with_plank(
        cfg, active_profile, mutara_desktop_ui_is_plank_installed()
    );
}

static bool resolve_config_path_with_env(
    const char *env_name,
    const char *leaf_name,
    char *out,
    size_t cap
) {
    if (!out || cap == 0) {
        return false;
    }
    out[0] = '\0';
    const char *ov = getenv(env_name);
    if (ov && ov[0] != '\0') {
        int n = snprintf(out, cap, "%s", ov);
        return n > 0 && (size_t)n < cap;
    }
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] != '\0') {
        int n = snprintf(out, cap, "%s/mutara/%s", xdg, leaf_name);
        return n > 0 && (size_t)n < cap;
    }
    const char *home = getenv("HOME");
    if (!home || home[0] == '\0') {
        return false;
    }
    int n = snprintf(out, cap, "%s/.config/mutara/%s", home, leaf_name);
    return n > 0 && (size_t)n < cap;
}

bool mutara_desktop_ui_default_path(char *out, size_t cap) {
    return resolve_config_path_with_env("MUTARA_DESKTOP_UI_CONF", "desktop-ui.conf", out, cap);
}

bool mutara_active_profile_default_path(char *out, size_t cap) {
    return resolve_config_path_with_env("MUTARA_ACTIVE_PROFILE_FILE", "active-profile", out, cap);
}

MutaraEffectiveDesktopUi mutara_desktop_ui_load_effective(MutaraDesktopUiConfig *out_raw) {
    MutaraDesktopUiConfig raw = mutara_desktop_ui_default();
    char cfg_path[PATH_MAX];
    if (mutara_desktop_ui_default_path(cfg_path, sizeof(cfg_path))) {
        (void)mutara_desktop_ui_load_file(cfg_path, &raw);
    }
    if (out_raw) {
        *out_raw = raw;
    }
    char prof_path[PATH_MAX];
    char prof_buf[128] = {0};
    if (mutara_active_profile_default_path(prof_path, sizeof(prof_path))) {
        (void)read_regular_text_bounded(prof_path, prof_buf, sizeof(prof_buf));
    }
    return mutara_desktop_ui_resolve_effective(&raw, prof_buf);
}

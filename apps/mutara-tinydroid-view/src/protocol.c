// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti

#include "protocol.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TD_MAX_DIM 8192

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0]
        | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16)
        | ((uint32_t)p[3] << 24);
}

static uint32_t rgba_le_to_cairo_rgb24(uint32_t c) {
    // Web Canvas ImageData Uint32 on little-endian: byte0=R, byte1=G, byte2=B, byte3=A
    // Cairo CAIRO_FORMAT_RGB24 native uint32: 0xFF000000 | (R << 16) | (G << 8) | B
    uint32_t r = c & 0xFFu;
    uint32_t g = (c >> 8) & 0xFFu;
    uint32_t b = (c >> 16) & 0xFFu;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void td_framebuffer_init(td_framebuffer_t *fb) {
    if (!fb) return;
    fb->width = 0;
    fb->height = 0;
    fb->pixels = NULL;
}

void td_framebuffer_free(td_framebuffer_t *fb) {
    if (!fb) return;
    free(fb->pixels);
    fb->pixels = NULL;
    fb->width = 0;
    fb->height = 0;
}

int td_decode_rle_frame(
    const uint8_t *buf,
    size_t len,
    td_framebuffer_t *fb,
    td_rect_t *dirty_out
) {
    if (!buf || !fb || len < 4) {
        return TD_ERR_INVALID;
    }

    uint16_t w_screen = read_u16_le(buf);
    if (w_screen == 0) {
        // Audio packet: 4-byte header (0, 0) + interleaved stereo 48 kHz PCM16LE
        if ((len - 4) % 4 != 0) {
            return TD_ERR_INVALID;
        }
        return TD_FRAME_AUDIO;
    }

    if (len < 12 || ((len - 12) % 4) != 0) {
        return TD_ERR_INVALID;
    }

    uint16_t h_screen = read_u16_le(buf + 2);
    uint16_t rx = read_u16_le(buf + 4);
    uint16_t ry = read_u16_le(buf + 6);
    uint16_t rw = read_u16_le(buf + 8);
    uint16_t rh = read_u16_le(buf + 10);

    if (w_screen > TD_MAX_DIM || h_screen == 0 || h_screen > TD_MAX_DIM) {
        return TD_ERR_BOUNDS;
    }
    if (rw == 0 || rh == 0) {
        return TD_ERR_BOUNDS;
    }
    if ((uint32_t)rx + (uint32_t)rw > (uint32_t)w_screen ||
        (uint32_t)ry + (uint32_t)rh > (uint32_t)h_screen) {
        return TD_ERR_BOUNDS;
    }

    if (fb->width != (int)w_screen || fb->height != (int)h_screen || !fb->pixels) {
        size_t total_px = (size_t)w_screen * (size_t)h_screen;
        uint32_t *next_px = (uint32_t *)calloc(total_px, sizeof(uint32_t));
        if (!next_px) {
            return TD_ERR_NOMEM;
        }
        free(fb->pixels);
        fb->pixels = next_px;
        fb->width = (int)w_screen;
        fb->height = (int)h_screen;
    }

    size_t words = (len - 12) / 4;
    const uint8_t *d = buf + 12;
    size_t idx = 0;

    for (uint32_t row = ry; row < (uint32_t)ry + (uint32_t)rh; row++) {
        size_t q = (size_t)row * (size_t)w_screen + (size_t)rx;
        size_t z = q + (size_t)rw;
        while (q < z) {
            if (idx >= words) {
                return TD_ERR_BOUNDS;
            }
            uint32_t k = read_u32_le(d + idx * 4);
            idx++;
            if (k & 0x80000000u) {
                uint32_t m = k & 0xFFFFu;
                if (m == 0 || q + m > z || idx + m > words) {
                    return TD_ERR_BOUNDS;
                }
                for (uint32_t j = 0; j < m; j++) {
                    uint32_t raw_c = read_u32_le(d + (idx + j) * 4);
                    fb->pixels[q + j] = rgba_le_to_cairo_rgb24(raw_c);
                }
                idx += m;
                q += m;
            } else {
                if (k == 0 || q + k > z || idx >= words) {
                    return TD_ERR_BOUNDS;
                }
                uint32_t fill_c = rgba_le_to_cairo_rgb24(read_u32_le(d + idx * 4));
                idx++;
                for (uint32_t j = 0; j < k; j++) {
                    fb->pixels[q + j] = fill_c;
                }
                q += k;
            }
        }
    }

    if (dirty_out) {
        dirty_out->x = (int)rx;
        dirty_out->y = (int)ry;
        dirty_out->w = (int)rw;
        dirty_out->h = (int)rh;
    }
    return TD_FRAME_VIDEO;
}

int td_map_widget_to_device_coords(
    int widget_w,
    int widget_h,
    int fb_w,
    int fb_h,
    double wx,
    double wy,
    int *out_x,
    int *out_y
) {
    if (widget_w <= 0 || widget_h <= 0 || fb_w <= 0 || fb_h <= 0 || !out_x || !out_y) {
        return TD_ERR_INVALID;
    }
    double sx = (double)widget_w / (double)fb_w;
    double sy = (double)widget_h / (double)fb_h;
    double scale = sx < sy ? sx : sy;
    if (scale <= 0.0) {
        return TD_ERR_INVALID;
    }
    double ox = ((double)widget_w - scale * (double)fb_w) * 0.5;
    double oy = ((double)widget_h - scale * (double)fb_h) * 0.5;
    int dx = (int)llround((wx - ox) / scale);
    int dy = (int)llround((wy - oy) / scale);
    if (dx < 0) dx = 0;
    if (dy < 0) dy = 0;
    if (dx >= fb_w) dx = fb_w - 1;
    if (dy >= fb_h) dy = fb_h - 1;
    *out_x = dx;
    *out_y = dy;
    return 0;
}

int td_map_gdk_key_to_android(uint32_t keyval) {
    switch (keyval) {
        case GDK_KEY_BackSpace: return 67;
        case GDK_KEY_Return:
        case GDK_KEY_KP_Enter:  return 66;
        case GDK_KEY_Tab:
        case GDK_KEY_ISO_Left_Tab: return 61;
        case GDK_KEY_Escape:    return 4;
        case GDK_KEY_Up:        return 19;
        case GDK_KEY_Down:      return 20;
        case GDK_KEY_Left:      return 21;
        case GDK_KEY_Right:     return 22;
        case GDK_KEY_Delete:    return 112;
        case GDK_KEY_Home:      return 122;
        case GDK_KEY_End:       return 123;
        case GDK_KEY_Page_Up:   return 92;
        case GDK_KEY_Page_Down: return 93;
        case GDK_KEY_space:     return 62;
        case GDK_KEY_Shift_L:   return 59;
        case GDK_KEY_Shift_R:   return 60;
        case GDK_KEY_Control_L: return 113;
        case GDK_KEY_Control_R: return 114;
        default: break;
    }
    return 0;
}

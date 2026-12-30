// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
// TinyDroid RLE dirty-rect framebuffer & input protocol codec.

#ifndef MUTARA_TINYDROID_PROTOCOL_H
#define MUTARA_TINYDROID_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

enum {
    TD_FRAME_VIDEO = 0,
    TD_FRAME_AUDIO = 1,
    TD_ERR_INVALID = -1,
    TD_ERR_BOUNDS  = -2,
    TD_ERR_NOMEM   = -3
};

typedef struct {
    int width;
    int height;
    uint32_t *pixels; // Cairo CAIRO_FORMAT_RGB24 native-endian 0xFFRRGGBB
} td_framebuffer_t;

typedef struct {
    int x;
    int y;
    int w;
    int h;
} td_rect_t;

void td_framebuffer_init(td_framebuffer_t *fb);
void td_framebuffer_free(td_framebuffer_t *fb);

int td_decode_rle_frame(
    const uint8_t *buf,
    size_t len,
    td_framebuffer_t *fb,
    td_rect_t *dirty_out
);

int td_map_widget_to_device_coords(
    int widget_w,
    int widget_h,
    int fb_w,
    int fb_h,
    double wx,
    double wy,
    int *out_x,
    int *out_y
);

int td_map_gdk_key_to_android(uint32_t keyval);

#endif

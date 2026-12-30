// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
// Unit tests for TinyDroid RLE dirty-rect framebuffer decoder, PCM16 packet detection,
// bounds validation, WebSocket frame codec, and GDK-to-Android keycode mapping.

#include "../src/protocol.h"
#include "../src/ws_client.h"

#include <assert.h>
#include <gdk/gdkkeysyms.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static void write_u16_le(uint8_t *dst, uint16_t v) {
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
    dst[2] = (uint8_t)((v >> 16) & 0xFFu);
    dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void test_rle_solid_and_literal_runs_and_rgba_to_cairo_bgra(void) {
    td_framebuffer_t fb;
    td_framebuffer_init(&fb);

    // 4x2 screen, dirty rect at (0, 0) size 4x2:
    // Row 0: solid run of 4 pixels with Web Canvas RGBA uint32 0xFF332211 (R=0x11, G=0x22, B=0x33, A=0xFF)
    //        -> Cairo RGB24 on little-endian x86_64 expects 0xFF112233 (R=0x11<<16 | G=0x22<<8 | B=0x33)
    // Row 1: literal run (0x80000000 | 4) of 4 distinct pixels
    uint8_t pkt[12 + (2 + 5) * 4];
    memset(pkt, 0, sizeof(pkt));
    write_u16_le(pkt + 0, 4); // W
    write_u16_le(pkt + 2, 2); // H
    write_u16_le(pkt + 4, 0); // x
    write_u16_le(pkt + 6, 0); // y
    write_u16_le(pkt + 8, 4); // w
    write_u16_le(pkt + 10, 2); // n (height)

    size_t off = 12;
    // Row 0: count=4, color=0xFF332211 (R=0x11, G=0x22, B=0x33)
    write_u32_le(pkt + off, 4); off += 4;
    write_u32_le(pkt + off, 0xFF332211u); off += 4;
    // Row 1: literal flag | 4
    write_u32_le(pkt + off, 0x80000004u); off += 4;
    write_u32_le(pkt + off, 0xFF0000FFu); off += 4; // R=0xFF, G=0, B=0 -> Cairo 0xFFFF0000
    write_u32_le(pkt + off, 0xFF00FF00u); off += 4; // R=0, G=0xFF, B=0 -> Cairo 0xFF00FF00
    write_u32_le(pkt + off, 0xFFFF0000u); off += 4; // R=0, G=0, B=0xFF -> Cairo 0xFF0000FF
    write_u32_le(pkt + off, 0xFFFFFFFFu); off += 4; // White -> Cairo 0xFFFFFFFF

    td_rect_t dirty = {0};
    int rc = td_decode_rle_frame(pkt, off, &fb, &dirty);
    assert(rc == TD_FRAME_VIDEO);
    assert(fb.width == 4 && fb.height == 2);
    assert(dirty.x == 0 && dirty.y == 0 && dirty.w == 4 && dirty.h == 2);

    for (int col = 0; col < 4; col++) {
        assert(fb.pixels[col] == 0xFF112233u);
    }
    assert(fb.pixels[4] == 0xFFFF0000u);
    assert(fb.pixels[5] == 0xFF00FF00u);
    assert(fb.pixels[6] == 0xFF0000FFu);
    assert(fb.pixels[7] == 0xFFFFFFFFu);

    td_framebuffer_free(&fb);
}

static void test_audio_packet_detection_and_bounds_rejection(void) {
    td_framebuffer_t fb;
    td_framebuffer_init(&fb);
    td_rect_t dirty = {0};

    // Audio packet starts with u16[0] == 0 followed by 2 padding bytes + PCM16 samples
    uint8_t audio_pkt[12] = {0, 0, 0, 0, 0x10, 0x00, 0xF0, 0xFF, 0x20, 0x00, 0xE0, 0xFF};
    assert(td_decode_rle_frame(audio_pkt, sizeof(audio_pkt), &fb, &dirty) == TD_FRAME_AUDIO);

    // Truncated packet (< 12 bytes video)
    uint8_t short_pkt[8] = {4, 0, 2, 0, 0, 0, 0, 0};
    assert(td_decode_rle_frame(short_pkt, sizeof(short_pkt), &fb, &dirty) < 0);

    // Out-of-bounds dirty rectangle (x + w > W)
    uint8_t oob_rect[20] = {0};
    write_u16_le(oob_rect + 0, 10);
    write_u16_le(oob_rect + 2, 10);
    write_u16_le(oob_rect + 4, 8);
    write_u16_le(oob_rect + 6, 0);
    write_u16_le(oob_rect + 8, 5); // 8 + 5 > 10!
    write_u16_le(oob_rect + 10, 1);
    assert(td_decode_rle_frame(oob_rect, sizeof(oob_rect), &fb, &dirty) < 0);

    // Truncated literal run (claims 10 literal u32s, only 1 u32 left in buffer)
    uint8_t trunc_lit[20] = {0};
    write_u16_le(trunc_lit + 0, 10);
    write_u16_le(trunc_lit + 2, 1);
    write_u16_le(trunc_lit + 4, 0);
    write_u16_le(trunc_lit + 6, 0);
    write_u16_le(trunc_lit + 8, 10);
    write_u16_le(trunc_lit + 10, 1);
    write_u32_le(trunc_lit + 12, 0x8000000Au);
    write_u32_le(trunc_lit + 16, 0xFFFFFFFFu);
    assert(td_decode_rle_frame(trunc_lit, sizeof(trunc_lit), &fb, &dirty) < 0);

    // Solid run overflowing row width (claims 5 pixels for a 4-pixel dirty row)
    uint8_t row_ovf[20] = {0};
    write_u16_le(row_ovf + 0, 4);
    write_u16_le(row_ovf + 2, 1);
    write_u16_le(row_ovf + 4, 0);
    write_u16_le(row_ovf + 6, 0);
    write_u16_le(row_ovf + 8, 4);
    write_u16_le(row_ovf + 10, 1);
    write_u32_le(row_ovf + 12, 5);
    write_u32_le(row_ovf + 16, 0xFFFFFFFFu);
    assert(td_decode_rle_frame(row_ovf, sizeof(row_ovf), &fb, &dirty) < 0);

    td_framebuffer_free(&fb);
}

static void test_gdk_key_mapping_and_coordinate_mapping(void) {
    assert(td_map_gdk_key_to_android(GDK_KEY_BackSpace) == 67);
    assert(td_map_gdk_key_to_android(GDK_KEY_Return) == 66);
    assert(td_map_gdk_key_to_android(GDK_KEY_Escape) == 4);
    assert(td_map_gdk_key_to_android(GDK_KEY_Tab) == 61);
    assert(td_map_gdk_key_to_android(GDK_KEY_Up) == 19);
    assert(td_map_gdk_key_to_android(GDK_KEY_Down) == 20);
    assert(td_map_gdk_key_to_android(GDK_KEY_Left) == 21);
    assert(td_map_gdk_key_to_android(GDK_KEY_Right) == 22);

    int gx = -1, gy = -1;
    // Letterboxed 360x640 phone inside 720x640 widget: scale=1.0, x_offset=180
    assert(td_map_widget_to_device_coords(720, 640, 360, 640, 360.0, 320.0, &gx, &gy) == 0);
    assert(gx == 180 && gy == 320);

    // Masking sanity check for client WebSocket frame builder
    uint8_t mask[4] = {0x12, 0x34, 0x56, 0x78};
    uint8_t frame[32];
    size_t flen = td_ws_build_masked_frame(0x01, (const uint8_t *)"ok", 2, mask, frame, sizeof(frame));
    assert(flen == 8);
    assert(frame[0] == 0x81);
    assert(frame[1] == (0x80 | 2));
    assert((frame[6] ^ mask[0]) == 'o');
    assert((frame[7] ^ mask[1]) == 'k');

    // Ping (0x09) must be returned to caller without unlocked write inside td_ws_read_frame,
    // so caller can reply under ws_write_lock via td_ws_send_pong()
    int sv[2] = {-1, -1};
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    assert(setsockopt(sv[0], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
    assert(setsockopt(sv[1], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
    uint8_t srv_ping[6] = {0x89, 0x04, 'p', 'i', 'n', 'g'};
    assert(send(sv[0], srv_ping, sizeof(srv_ping), 0) == (ssize_t)sizeof(srv_ping));
    uint8_t op = 0;
    uint8_t *pl = NULL;
    size_t plen = 0;
    assert(td_ws_read_frame(sv[1], &op, &pl, &plen) == 0);
    assert(op == 0x09);
    assert(plen == 4 && memcmp(pl, "ping", 4) == 0);
    uint8_t probe = 0;
    assert(recv(sv[0], &probe, 1, MSG_DONTWAIT) < 0);
    assert(td_ws_send_pong(sv[1], pl, plen) == 0);
    uint8_t pong_wire[10] = {0};
    assert(recv(sv[0], pong_wire, sizeof(pong_wire), 0) == (ssize_t)sizeof(pong_wire));
    assert(pong_wire[0] == 0x8A);
    assert(pong_wire[1] == (0x80 | 4));
    free(pl);
    close(sv[0]);
    close(sv[1]);
}

int main(void) {
    test_rle_solid_and_literal_runs_and_rgba_to_cairo_bgra();
    test_audio_packet_detection_and_bounds_rejection();
    test_gdk_key_mapping_and_coordinate_mapping();
    printf("ALL TINYDROID PROTOCOL TESTS PASSED.\n");
    return 0;
}

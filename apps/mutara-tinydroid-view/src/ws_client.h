// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti
// Minimal RFC 6455 localhost WebSocket client for TinyDroid --serve.

#ifndef MUTARA_TINYDROID_WS_CLIENT_H
#define MUTARA_TINYDROID_WS_CLIENT_H

#include <stddef.h>
#include <stdint.h>

size_t td_ws_build_masked_frame(
    uint8_t opcode,
    const uint8_t *payload,
    size_t payload_len,
    const uint8_t mask[4],
    uint8_t *out_buf,
    size_t out_cap
);

int td_ws_connect_localhost(uint16_t port);
int td_ws_send_text(int fd, const char *text);
int td_ws_send_binary(int fd, const uint8_t *data, size_t len);
int td_ws_send_pong(int fd, const uint8_t *data, size_t len);
int td_ws_read_frame(int fd, uint8_t *out_opcode, uint8_t **out_payload, size_t *out_len);

#endif

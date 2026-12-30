// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Mukti

#define _POSIX_C_SOURCE 200809L

#include "ws_client.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define TD_WS_MAX_PAYLOAD (16u * 1024u * 1024u)

static int write_all(int fd, const uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

static int read_exact(int fd, uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = recv(fd, buf + off, len - off, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        off += (size_t)n;
    }
    return 0;
}

size_t td_ws_build_masked_frame(
    uint8_t opcode,
    const uint8_t *payload,
    size_t payload_len,
    const uint8_t mask[4],
    uint8_t *out_buf,
    size_t out_cap
) {
    size_t hdr_len = 2 + 4;
    if (payload_len >= 126 && payload_len <= 65535) {
        hdr_len += 2;
    } else if (payload_len > 65535) {
        hdr_len += 8;
    }
    if (!out_buf || out_cap < hdr_len + payload_len) {
        return 0;
    }

    size_t pos = 0;
    out_buf[pos++] = (uint8_t)(0x80u | (opcode & 0x0Fu));
    if (payload_len < 126) {
        out_buf[pos++] = (uint8_t)(0x80u | payload_len);
    } else if (payload_len <= 65535) {
        out_buf[pos++] = (uint8_t)(0x80u | 126u);
        out_buf[pos++] = (uint8_t)((payload_len >> 8) & 0xFFu);
        out_buf[pos++] = (uint8_t)(payload_len & 0xFFu);
    } else {
        out_buf[pos++] = (uint8_t)(0x80u | 127u);
        uint64_t plen = (uint64_t)payload_len;
        for (int s = 56; s >= 0; s -= 8) {
            out_buf[pos++] = (uint8_t)((plen >> s) & 0xFFu);
        }
    }

    memcpy(out_buf + pos, mask, 4);
    pos += 4;
    for (size_t i = 0; i < payload_len; i++) {
        out_buf[pos + i] = payload[i] ^ mask[i & 3u];
    }
    return pos + payload_len;
}

static void next_mask(uint8_t mask[4]) {
    static uint32_t seed = 0x9E3779B9u;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    seed ^= (uint32_t)ts.tv_nsec + 0x85EBCA6Bu;
    seed = (seed << 13) | (seed >> 19);
    mask[0] = (uint8_t)(seed & 0xFFu);
    mask[1] = (uint8_t)((seed >> 8) & 0xFFu);
    mask[2] = (uint8_t)((seed >> 16) & 0xFFu);
    mask[3] = (uint8_t)((seed >> 24) & 0xFFu);
}

int td_ws_connect_localhost(uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    int one = 1;
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }

    char req[256];
    int rlen = snprintf(
        req,
        sizeof(req),
        "GET /ws HTTP/1.1\r\n"
        "Host: 127.0.0.1:%u\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 13\r\n\r\n",
        (unsigned)port
    );
    if (rlen <= 0 || write_all(fd, (const uint8_t *)req, (size_t)rlen) < 0) {
        close(fd);
        return -1;
    }

    // Read HTTP response headers until "\r\n\r\n"
    char resp[1024];
    size_t got = 0;
    while (got + 1 < sizeof(resp)) {
        if (read_exact(fd, (uint8_t *)(resp + got), 1) < 0) {
            close(fd);
            return -1;
        }
        got++;
        resp[got] = '\0';
        if (got >= 4 && memcmp(resp + got - 4, "\r\n\r\n", 4) == 0) {
            break;
        }
    }
    if (strstr(resp, " 101 ") == NULL) {
        close(fd);
        return -1;
    }
    return fd;
}

static int send_frame(int fd, uint8_t opcode, const uint8_t *data, size_t len) {
    if (fd < 0) return -1;
    uint8_t mask[4];
    next_mask(mask);
    size_t cap = len + 16;
    uint8_t stack_buf[512];
    uint8_t *buf = cap <= sizeof(stack_buf) ? stack_buf : (uint8_t *)malloc(cap);
    if (!buf) return -1;
    size_t flen = td_ws_build_masked_frame(opcode, data, len, mask, buf, cap);
    int rc = flen > 0 ? write_all(fd, buf, flen) : -1;
    if (buf != stack_buf) free(buf);
    return rc;
}

int td_ws_send_text(int fd, const char *text) {
    if (!text) return -1;
    return send_frame(fd, 0x01, (const uint8_t *)text, strlen(text));
}

int td_ws_send_binary(int fd, const uint8_t *data, size_t len) {
    return send_frame(fd, 0x02, data, len);
}

int td_ws_read_frame(int fd, uint8_t *out_opcode, uint8_t **out_payload, size_t *out_len) {
    if (fd < 0 || !out_opcode || !out_payload || !out_len) return -1;
    *out_payload = NULL;
    *out_len = 0;

    for (;;) {
        uint8_t hdr[2];
        if (read_exact(fd, hdr, 2) < 0) return -1;
        uint8_t opcode = hdr[0] & 0x0Fu;
        int masked = (hdr[1] & 0x80u) != 0;
        uint64_t plen = hdr[1] & 0x7Fu;

        if (plen == 126) {
            uint8_t ext[2];
            if (read_exact(fd, ext, 2) < 0) return -1;
            plen = ((uint64_t)ext[0] << 8) | (uint64_t)ext[1];
        } else if (plen == 127) {
            uint8_t ext[8];
            if (read_exact(fd, ext, 8) < 0) return -1;
            plen = 0;
            for (int i = 0; i < 8; i++) {
                plen = (plen << 8) | (uint64_t)ext[i];
            }
        }
        if (plen > TD_WS_MAX_PAYLOAD) return -1;

        uint8_t mask[4] = {0};
        if (masked && read_exact(fd, mask, 4) < 0) return -1;

        uint8_t *buf = (uint8_t *)malloc((size_t)plen + 1u);
        if (!buf) return -1;
        if (plen > 0 && read_exact(fd, buf, (size_t)plen) < 0) {
            free(buf);
            return -1;
        }
        if (masked) {
            for (size_t i = 0; i < (size_t)plen; i++) {
                buf[i] ^= mask[i & 3u];
            }
        }
        buf[plen] = '\0';

        if (opcode == 0x08) { // Close
            free(buf);
            return -1;
        }
        if (opcode == 0x09) { // Ping -> Pong
            (void)send_frame(fd, 0x0A, buf, (size_t)plen);
            free(buf);
            continue;
        }
        if (opcode == 0x0A) { // Pong
            free(buf);
            continue;
        }

        *out_opcode = opcode;
        *out_payload = buf;
        *out_len = (size_t)plen;
        return 0;
    }
}

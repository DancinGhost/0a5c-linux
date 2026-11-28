/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) Packet Inspector & Wire Diagnostic CLI
 * Copyright (C) 2026 0a5c-linux contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 */

#include "../core/bcm5880_proto.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int
hex_val(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

static bool
parse_hex_string(const char *s, uint8_t *out, size_t max_len, size_t *out_len)
{
    size_t count = 0U;
    int    hi    = -1;

    while (*s != '\0') {
        int v;
        if (isspace((unsigned char)*s) || *s == ':' || *s == '-') {
            s++;
            continue;
        }
        v = hex_val(*s);
        if (v < 0) {
            return false;
        }
        if (hi < 0) {
            hi = v;
        } else {
            if (count >= max_len) {
                return false;
            }
            out[count++] = (uint8_t)((hi << 4) | v);
            hi = -1;
        }
        s++;
    }
    if (hi >= 0) {
        return false;
    }
    *out_len = count;
    return true;
}

static const char *
cmd_name(uint16_t cmd_id)
{
    switch (cmd_id) {
    case BCM5880_CMD_OPEN:             return "OPEN";
    case BCM5880_CMD_CLOSE:            return "CLOSE";
    case BCM5880_CMD_GET_FW_INFO:      return "GET_FW_INFO";
    case BCM5880_CMD_CANCEL:           return "CANCEL";
    case BCM5880_CMD_FP_INIT:          return "FP_INIT";
    case BCM5880_CMD_FP_ENROLL_BEGIN:  return "FP_ENROLL_BEGIN";
    case BCM5880_CMD_FP_CAPTURE_SWIPE: return "FP_CAPTURE_SWIPE";
    case BCM5880_CMD_FP_ENROLL_COMMIT: return "FP_ENROLL_COMMIT";
    case BCM5880_CMD_FP_VERIFY:        return "FP_VERIFY";
    case BCM5880_CMD_FP_IDENTIFY:      return "FP_IDENTIFY";
    case BCM5880_CMD_FP_LIST:          return "FP_LIST";
    case BCM5880_CMD_FP_DELETE:        return "FP_DELETE";
    case BCM5880_CMD_FP_CLEAR:         return "FP_CLEAR";
    default:                           return "UNKNOWN";
    }
}

static const char *
intr_name(uint8_t ev)
{
    switch (ev) {
    case BCM5880_INTR_IDLE:           return "IDLE";
    case BCM5880_INTR_FINGER_PRESENT: return "FINGER_PRESENT";
    case BCM5880_INTR_SWIPE_GOOD:     return "SWIPE_GOOD";
    case BCM5880_INTR_SWIPE_RETRY:    return "SWIPE_RETRY";
    case BCM5880_INTR_SENSOR_FAULT:   return "SENSOR_FAULT";
    case BCM5880_INTR_CANCEL_ACK:     return "CANCEL_ACK";
    default:                          return "UNKNOWN";
    }
}

static int
cmd_decode_cv(const char *hex)
{
    uint8_t          buf[BCM5880_MAX_MSG_SIZE];
    size_t           len = 0U;
    bcm5880_cv_msg_t msg;
    uint32_t         i;

    if (!parse_hex_string(hex, buf, sizeof(buf), &len)) {
        fprintf(stderr, "error: invalid hex input\n");
        return 1;
    }
    if (!bcm5880_cv_decode_resp(buf, len, &msg)) {
        fprintf(stderr, "error: malformed ControlVault packet (len=%zu)\n", len);
        return 1;
    }

    printf("ControlVault Packet (%zu bytes):\n", len);
    printf("  version:        %u\n", msg.version);
    printf("  cmd_id:         0x%04x (%s)\n", msg.cmd_id, cmd_name(msg.cmd_id));
    printf("  flags:          0x%04x\n", msg.flags);
    printf("  lib_version:    0x%08x\n", msg.lib_version);
    printf("  session_handle: 0x%08x\n", msg.session_handle);
    printf("  status:         0x%08x\n", msg.status);
    printf("  seq_id:         %u\n", msg.seq_id);
    printf("  num_params:     %u\n", msg.num_params);

    for (i = 0U; i < msg.num_params; i++) {
        uint32_t j;
        printf("  param[%u]: type=0x%04x len=%u data=",
               i, msg.params[i].type, msg.params[i].len);
        for (j = 0U; j < msg.params[i].len; j++) {
            printf("%02x", msg.params[i].data[j]);
        }
        printf("\n");
    }
    return 0;
}

static int
cmd_decode_intr(const char *hex)
{
    uint8_t            buf[BCM5880_INTR_PKT_SIZE];
    size_t             len = 0U;
    bcm5880_intr_msg_t intr;

    if (!parse_hex_string(hex, buf, sizeof(buf), &len)) {
        fprintf(stderr, "error: invalid hex input\n");
        return 1;
    }
    if (!bcm5880_intr_decode(buf, len, &intr)) {
        fprintf(stderr, "error: invalid 0x85 interrupt packet (len=%zu)\n", len);
        return 1;
    }

    printf("BCM5880 Interrupt Notification (%zu bytes):\n", len);
    printf("  event_type:   0x%02x (%s)\n", intr.event_type, intr_name(intr.event_type));
    printf("  retry_reason: 0x%02x\n", intr.retry_reason);
    printf("  quality:      %u\n", intr.quality);
    printf("  flags:        0x%02x\n", intr.flags);
    printf("  seq_id:       %u\n", intr.seq_id);
    printf("  aux_status:   0x%08x\n", intr.aux_status);
    return 0;
}

static int
cmd_encode_probe(void)
{
    bcm5880_cv_msg_t msg;
    uint8_t          buf[BCM5880_MAX_MSG_SIZE];
    size_t           len = 0U;
    size_t           i;

    bcm5880_cv_msg_init(&msg, BCM5880_CMD_GET_FW_INFO, 0U, 1U);
    if (!bcm5880_cv_encode_cmd(&msg, buf, sizeof(buf), &len)) {
        fprintf(stderr, "error: failed to encode probe packet\n");
        return 1;
    }

    for (i = 0U; i < len; i++) {
        printf("%02x", buf[i]);
    }
    printf("\n");
    return 0;
}

static void
print_usage(const char *prog)
{
    fprintf(stderr,
            "Usage:\n"
            "  %s decode-cv <hex>\n"
            "  %s decode-intr <hex>\n"
            "  %s encode-probe\n",
            prog, prog, prog);
}

int
main(int argc, char **argv)
{
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "decode-cv") == 0 && argc >= 3) {
        return cmd_decode_cv(argv[2]);
    }
    if (strcmp(argv[1], "decode-intr") == 0 && argc >= 3) {
        return cmd_decode_intr(argv[2]);
    }
    if (strcmp(argv[1], "encode-probe") == 0) {
        return cmd_encode_probe();
    }

    print_usage(argv[0]);
    return 1;
}

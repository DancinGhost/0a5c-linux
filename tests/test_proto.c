/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright (C) 2026 0a5c-linux contributors
 * Unit Tests: ControlVault Wire Protocol, Bulk Framing, Interrupt & Template Codec
 */

#include "bcm5880_proto.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void
test_cv_roundtrip_and_alignment(void)
{
    bcm5880_cv_msg_t in_msg;
    bcm5880_cv_msg_t out_msg;
    uint8_t          buf[BCM5880_MAX_MSG_SIZE];
    size_t           encoded_len = 0U;
    uint8_t          odd_bytes[5] = { 0xaaU, 0xbbU, 0xccU, 0xddU, 0xeeU };
    const bcm5880_cv_param_t *p0;
    const bcm5880_cv_param_t *p1;

    bcm5880_cv_msg_init(&in_msg, BCM5880_CMD_FP_VERIFY, 0x12345678U, 42U);
    assert(bcm5880_cv_msg_add_u32(&in_msg, BCM5880_PARAM_U32, 0xdeadbeefU));
    assert(bcm5880_cv_msg_add_bytes(&in_msg, BCM5880_PARAM_BYTES, odd_bytes, sizeof(odd_bytes)));

    assert(bcm5880_cv_encode_cmd(&in_msg, buf, sizeof(buf), &encoded_len));
    /* Header (44) + p0 (8 + 4) + p1 (8 + align4(5)=8) = 72 */
    assert(encoded_len == 72U);
    assert(bcm5880_read_le32(&buf[0x00U]) == 1U);
    assert(bcm5880_read_le32(&buf[0x04U]) == 72U);
    assert(bcm5880_read_le16(&buf[0x08U]) == BCM5880_CMD_FP_VERIFY);
    assert(bcm5880_read_le32(&buf[0x10U]) == 0x12345678U);
    assert(bcm5880_read_le32(&buf[0x18U]) == 42U);
    assert(bcm5880_read_le32(&buf[0x28U]) == 2U);

    assert(bcm5880_cv_decode_resp(buf, encoded_len, &out_msg));
    assert(out_msg.cmd_id == BCM5880_CMD_FP_VERIFY);
    assert(out_msg.session_handle == 0x12345678U);
    assert(out_msg.seq_id == 42U);
    assert(out_msg.num_params == 2U);

    p0 = bcm5880_cv_find_param(&out_msg, BCM5880_PARAM_U32);
    p1 = bcm5880_cv_find_param(&out_msg, BCM5880_PARAM_BYTES);
    assert(p0 != NULL && p0->len == 4U);
    assert(bcm5880_read_le32(p0->data) == 0xdeadbeefU);
    assert(p1 != NULL && p1->len == 5U);
    assert(memcmp(p1->data, odd_bytes, sizeof(odd_bytes)) == 0);
}

static void
test_cv_adversarial_decoding(void)
{
    bcm5880_cv_msg_t msg;
    bcm5880_cv_msg_t out;
    uint8_t          buf[BCM5880_MAX_MSG_SIZE];
    size_t           len = 0U;

    bcm5880_cv_msg_init(&msg, BCM5880_CMD_OPEN, 0U, 1U);
    assert(bcm5880_cv_msg_add_u32(&msg, BCM5880_PARAM_U32, 7U));
    assert(bcm5880_cv_encode_cmd(&msg, buf, sizeof(buf), &len));

    /* Truncated header */
    assert(!bcm5880_cv_decode_resp(buf, 43U, &out));
    /* Bad version */
    buf[0] = 99U;
    assert(!bcm5880_cv_decode_resp(buf, len, &out));
    buf[0] = 1U;
    /* total_length larger than buffer */
    bcm5880_write_le32(&buf[4], (uint32_t)(len + 4U));
    assert(!bcm5880_cv_decode_resp(buf, len, &out));
    bcm5880_write_le32(&buf[4], (uint32_t)len);
    /* Excessive num_params */
    bcm5880_write_le32(&buf[0x28U], BCM5880_MAX_PARAMS + 1U);
    assert(!bcm5880_cv_decode_resp(buf, len, &out));
    bcm5880_write_le32(&buf[0x28U], 1U);
    /* Integer overflow in param len */
    bcm5880_write_le32(&buf[48], 0xfffffffcU);
    assert(!bcm5880_cv_decode_resp(buf, len, &out));
}

static void
test_bulk_segmentation_and_zlp(void)
{
    bcm5880_cv_msg_t    msg;
    bcm5880_tx_stream_t tx;
    bcm5880_tx_stream_t tx_next;
    uint8_t             twelve[12];
    uint8_t             chunk[BCM5880_BULK_PKT_SIZE];
    size_t              chunk_len = 0U;
    bool                is_done   = false;
    bcm5880_rx_accum_t  rx;
    bcm5880_rx_accum_t  rx_next;
    bcm5880_rx_status_t st = BCM5880_RX_ERR;

    /* 44 + 8 + 12 = 64 bytes -> exact multiple of 64 -> must emit ZLP! */
    memset(twelve, 0x5aU, sizeof(twelve));
    bcm5880_cv_msg_init(&msg, BCM5880_CMD_FP_INIT, 1U, 2U);
    assert(bcm5880_cv_msg_add_bytes(&msg, BCM5880_PARAM_BYTES, twelve, sizeof(twelve)));
    assert(bcm5880_tx_stream_init(&tx, &msg, true));
    assert(tx.total_len == 64U);
    assert(tx.need_zlp == true);

    assert(bcm5880_tx_slice_next(&tx, &tx_next, chunk, &chunk_len, &is_done));
    assert(chunk_len == 64U);
    assert(!is_done);
    tx = tx_next;

    /* Second slice must be the 0-byte ZLP */
    assert(bcm5880_tx_slice_next(&tx, &tx_next, chunk, &chunk_len, &is_done));
    assert(chunk_len == 0U);
    assert(is_done);
    tx = tx_next;

    /* No further slices */
    assert(!bcm5880_tx_slice_next(&tx, &tx_next, chunk, &chunk_len, &is_done));

    /* Multi-packet RX reassembly (>64 bytes) */
    bcm5880_cv_msg_init(&msg, BCM5880_CMD_FP_LIST, 9U, 10U);
    uint8_t big_payload[100];
    memset(big_payload, 0x33U, sizeof(big_payload));
    assert(bcm5880_cv_msg_add_bytes(&msg, BCM5880_PARAM_GALLERY, big_payload, sizeof(big_payload)));
    assert(bcm5880_tx_stream_init(&tx, &msg, true));
    assert(tx.total_len == 152U);

    bcm5880_rx_accum_init(&rx);
    while (bcm5880_tx_slice_next(&tx, &tx_next, chunk, &chunk_len, &is_done)) {
        tx = tx_next;
        if (chunk_len == 0U) {
            break;
        }
        bcm5880_rx_accum_feed(&rx, chunk, chunk_len, &rx_next, &st);
        rx = rx_next;
    }
    assert(st == BCM5880_RX_COMPLETE);
    assert(rx.received_len == 152U);

    bcm5880_cv_msg_t decoded;
    assert(bcm5880_cv_decode_resp(rx.buf, rx.received_len, &decoded));
    assert(decoded.cmd_id == BCM5880_CMD_FP_LIST);
}

static void
test_intr_and_template_codec(void)
{
    uint8_t            intr_raw[16];
    bcm5880_intr_msg_t intr;
    bcm5880_template_t t_in;
    bcm5880_template_t t_out;
    uint8_t            blob[BCM5880_TMPL_BLOB_SIZE];
    size_t             i;

    memset(intr_raw, 0, sizeof(intr_raw));
    intr_raw[0] = BCM5880_INTR_SWIPE_RETRY;
    intr_raw[1] = BCM5880_RETRY_TOO_FAST;
    intr_raw[2] = 40U;
    bcm5880_write_le32(&intr_raw[4], 99U);
    assert(bcm5880_intr_decode(intr_raw, sizeof(intr_raw), &intr));
    assert(intr.event_type == BCM5880_INTR_SWIPE_RETRY);
    assert(intr.retry_reason == BCM5880_RETRY_TOO_FAST);
    assert(intr.seq_id == 99U);

    /* Invalid event type rejected */
    intr_raw[0] = 0xfeU;
    assert(!bcm5880_intr_decode(intr_raw, sizeof(intr_raw), &intr));

    memset(&t_in, 0, sizeof(t_in));
    t_in.finger_id = 7U;
    t_in.flags     = 1U;
    t_in.slot_id   = 3U;
    for (i = 0U; i < BCM5880_HANDLE_LEN; i++) {
        t_in.cv_handle[i] = (uint8_t)(0xa0U + i);
    }

    assert(bcm5880_template_encode(&t_in, blob));
    assert(bcm5880_template_decode(blob, &t_out));
    assert(t_out.finger_id == 7U);
    assert(t_out.slot_id == 3U);
    assert(memcmp(t_out.cv_handle, t_in.cv_handle, BCM5880_HANDLE_LEN) == 0);

    /* Corrupting 1 bit must fail CRC32 check */
    blob[15] ^= 0x01U;
    assert(!bcm5880_template_decode(blob, &t_out));
}

int
main(void)
{
    test_cv_roundtrip_and_alignment();
    test_cv_adversarial_decoding();
    test_bulk_segmentation_and_zlp();
    test_intr_and_template_codec();
    printf("test_proto: all tests passed\n");
    return 0;
}

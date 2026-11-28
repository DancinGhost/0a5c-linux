/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) ControlVault Wire Protocol Codec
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

#include "bcm5880_proto.h"

#include <string.h>

static const uint8_t TMPL_MAGIC[4] = { 'F', 'P', '5', '8' };
#define TMPL_FORMAT_VER 1U

static size_t
align4(size_t n)
{
    return (n + 3U) & ~(size_t)3U;
}

uint16_t
bcm5880_read_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8U);
}

uint32_t
bcm5880_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8U) |
           ((uint32_t)p[2] << 16U) |
           ((uint32_t)p[3] << 24U);
}

void
bcm5880_write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8U) & 0xffU);
}

void
bcm5880_write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8U) & 0xffU);
    p[2] = (uint8_t)((v >> 16U) & 0xffU);
    p[3] = (uint8_t)((v >> 24U) & 0xffU);
}

uint32_t
bcm5880_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xffffffffU;
    size_t   i;

    if (data == NULL && len > 0U) {
        return 0U;
    }

    for (i = 0U; i < len; i++) {
        uint32_t bit;
        crc ^= (uint32_t)data[i];
        for (bit = 0U; bit < 8U; bit++) {
            uint32_t mask = (crc & 1U) ? 0xedb88320U : 0U;
            crc = (crc >> 1U) ^ mask;
        }
    }

    return crc ^ 0xffffffffU;
}

void
bcm5880_cv_msg_init(bcm5880_cv_msg_t *msg,
                    uint16_t          cmd_id,
                    uint32_t          session_handle,
                    uint32_t          seq_id)
{
    if (msg == NULL) {
        return;
    }
    memset(msg, 0, sizeof(*msg));
    msg->version        = BCM5880_CV_MAGIC_VER;
    msg->cmd_id         = cmd_id;
    msg->flags          = 0U;
    msg->lib_version    = BCM5880_CV_LIB_VER;
    msg->session_handle = session_handle;
    msg->status         = BCM5880_CV_OK;
    msg->seq_id         = seq_id;
    msg->num_params     = 0U;
}

bool
bcm5880_cv_msg_add_u32(bcm5880_cv_msg_t *msg,
                       uint32_t          type,
                       uint32_t          value)
{
    uint8_t raw[4];

    bcm5880_write_le32(raw, value);
    return bcm5880_cv_msg_add_bytes(msg, type, raw, sizeof(raw));
}

bool
bcm5880_cv_msg_add_bytes(bcm5880_cv_msg_t *msg,
                         uint32_t          type,
                         const uint8_t    *data,
                         size_t            len)
{
    bcm5880_cv_param_t *p;

    if (msg == NULL || msg->num_params >= BCM5880_MAX_PARAMS) {
        return false;
    }
    if (len > BCM5880_MAX_PARAM_LEN) {
        return false;
    }
    if (len > 0U && data == NULL) {
        return false;
    }

    p = &msg->params[msg->num_params];
    memset(p, 0, sizeof(*p));
    p->type = type;
    p->len  = (uint32_t)len;
    if (len > 0U) {
        memcpy(p->data, data, len);
    }
    msg->num_params++;
    return true;
}

bool
bcm5880_cv_encode_cmd(const bcm5880_cv_msg_t *msg,
                      uint8_t                *out_buf,
                      size_t                  out_cap,
                      size_t                 *out_len)
{
    size_t   cursor;
    uint32_t i;

    if (msg == NULL || out_buf == NULL || out_len == NULL) {
        return false;
    }
    if (msg->version != BCM5880_CV_MAGIC_VER || msg->num_params > BCM5880_MAX_PARAMS) {
        return false;
    }
    if (out_cap < BCM5880_CV_HEADER_SIZE) {
        return false;
    }

    memset(out_buf, 0, BCM5880_CV_HEADER_SIZE);
    cursor = BCM5880_CV_HEADER_SIZE;

    for (i = 0U; i < msg->num_params; i++) {
        const bcm5880_cv_param_t *p = &msg->params[i];
        size_t aligned;
        size_t entry_size;

        if (p->len > BCM5880_MAX_PARAM_LEN) {
            return false;
        }

        aligned = align4((size_t)p->len);
        if (aligned > BCM5880_MAX_MSG_SIZE - 8U) {
            return false;
        }
        entry_size = 8U + aligned;

        if (entry_size > out_cap - cursor || cursor + entry_size > BCM5880_MAX_MSG_SIZE) {
            return false;
        }

        bcm5880_write_le32(&out_buf[cursor], p->type);
        bcm5880_write_le32(&out_buf[cursor + 4U], p->len);
        if (aligned > 0U) {
            memset(&out_buf[cursor + 8U], 0, aligned);
        }
        if (p->len > 0U) {
            memcpy(&out_buf[cursor + 8U], p->data, p->len);
        }
        cursor += entry_size;
    }

    bcm5880_write_le32(&out_buf[0x00U], msg->version);
    bcm5880_write_le32(&out_buf[0x04U], (uint32_t)cursor);
    bcm5880_write_le16(&out_buf[0x08U], msg->cmd_id);
    bcm5880_write_le16(&out_buf[0x0aU], msg->flags);
    bcm5880_write_le32(&out_buf[0x0cU], msg->lib_version);
    bcm5880_write_le32(&out_buf[0x10U], msg->session_handle);
    bcm5880_write_le32(&out_buf[0x14U], msg->status);
    bcm5880_write_le32(&out_buf[0x18U], msg->seq_id);
    bcm5880_write_le32(&out_buf[0x28U], msg->num_params);

    *out_len = cursor;
    return true;
}

bool
bcm5880_cv_decode_resp(const uint8_t    *in_buf,
                       size_t            in_len,
                       bcm5880_cv_msg_t *out_msg)
{
    uint32_t version;
    uint32_t total_len;
    uint32_t num_params;
    size_t   cursor;
    uint32_t i;

    if (in_buf == NULL || out_msg == NULL) {
        return false;
    }
    if (in_len < BCM5880_CV_HEADER_SIZE || in_len > BCM5880_MAX_MSG_SIZE) {
        return false;
    }

    version   = bcm5880_read_le32(&in_buf[0x00U]);
    total_len = bcm5880_read_le32(&in_buf[0x04U]);
    num_params = bcm5880_read_le32(&in_buf[0x28U]);

    if (version != BCM5880_CV_MAGIC_VER) {
        return false;
    }
    if (total_len < BCM5880_CV_HEADER_SIZE ||
        total_len > in_len ||
        total_len > BCM5880_MAX_MSG_SIZE) {
        return false;
    }
    if (num_params > BCM5880_MAX_PARAMS) {
        return false;
    }

    memset(out_msg, 0, sizeof(*out_msg));
    out_msg->version        = version;
    out_msg->cmd_id         = bcm5880_read_le16(&in_buf[0x08U]);
    out_msg->flags          = bcm5880_read_le16(&in_buf[0x0aU]);
    out_msg->lib_version    = bcm5880_read_le32(&in_buf[0x0cU]);
    out_msg->session_handle = bcm5880_read_le32(&in_buf[0x10U]);
    out_msg->status         = bcm5880_read_le32(&in_buf[0x14U]);
    out_msg->seq_id         = bcm5880_read_le32(&in_buf[0x18U]);
    out_msg->num_params     = num_params;

    cursor = BCM5880_CV_HEADER_SIZE;
    for (i = 0U; i < num_params; i++) {
        uint32_t p_type;
        uint32_t p_len;
        size_t   aligned;
        size_t   rem;

        rem = (size_t)total_len - cursor;
        if (rem < 8U) {
            return false;
        }

        p_type = bcm5880_read_le32(&in_buf[cursor]);
        p_len  = bcm5880_read_le32(&in_buf[cursor + 4U]);
        if (p_len > BCM5880_MAX_PARAM_LEN) {
            return false;
        }

        aligned = align4((size_t)p_len);
        if (aligned > rem - 8U) {
            return false;
        }

        out_msg->params[i].type = p_type;
        out_msg->params[i].len  = p_len;
        if (p_len > 0U) {
            memcpy(out_msg->params[i].data, &in_buf[cursor + 8U], p_len);
        }

        cursor += 8U + aligned;
    }

    if (cursor != (size_t)total_len) {
        return false;
    }

    return true;
}

const bcm5880_cv_param_t *
bcm5880_cv_find_param(const bcm5880_cv_msg_t *msg, uint32_t type)
{
    uint32_t i;

    if (msg == NULL) {
        return NULL;
    }
    for (i = 0U; i < msg->num_params && i < BCM5880_MAX_PARAMS; i++) {
        if (msg->params[i].type == type) {
            return &msg->params[i];
        }
    }
    return NULL;
}

bool
bcm5880_tx_stream_init(bcm5880_tx_stream_t    *tx,
                       const bcm5880_cv_msg_t *msg,
                       bool                    allow_zlp)
{
    size_t encoded_len = 0U;

    if (tx == NULL || msg == NULL) {
        return false;
    }
    memset(tx, 0, sizeof(*tx));
    if (!bcm5880_cv_encode_cmd(msg, tx->buf, sizeof(tx->buf), &encoded_len)) {
        return false;
    }

    tx->total_len = encoded_len;
    tx->offset    = 0U;
    tx->need_zlp  = allow_zlp && ((encoded_len % BCM5880_BULK_PKT_SIZE) == 0U);
    tx->zlp_sent  = false;
    return true;
}

bool
bcm5880_tx_slice_next(const bcm5880_tx_stream_t *tx,
                      bcm5880_tx_stream_t       *next_tx,
                      uint8_t                    out_chunk[BCM5880_BULK_PKT_SIZE],
                      size_t                    *out_chunk_len,
                      bool                      *is_done)
{
    size_t remaining;
    size_t chunk_len;

    if (tx == NULL || next_tx == NULL || out_chunk == NULL ||
        out_chunk_len == NULL || is_done == NULL) {
        return false;
    }
    if (tx->total_len == 0U || tx->total_len > BCM5880_MAX_MSG_SIZE ||
        tx->offset > tx->total_len) {
        return false;
    }

    *next_tx = *tx;

    if (tx->offset < tx->total_len) {
        remaining = tx->total_len - tx->offset;
        chunk_len = remaining > BCM5880_BULK_PKT_SIZE
                        ? BCM5880_BULK_PKT_SIZE
                        : remaining;
        memcpy(out_chunk, &tx->buf[tx->offset], chunk_len);
        next_tx->offset = tx->offset + chunk_len;
        *out_chunk_len  = chunk_len;
        *is_done        = (next_tx->offset == next_tx->total_len) && !next_tx->need_zlp;
        return true;
    }

    if (tx->need_zlp && !tx->zlp_sent) {
        next_tx->zlp_sent = true;
        *out_chunk_len    = 0U;
        *is_done          = true;
        return true;
    }

    *out_chunk_len = 0U;
    *is_done       = true;
    return false;
}

void
bcm5880_rx_accum_init(bcm5880_rx_accum_t *rx)
{
    if (rx == NULL) {
        return;
    }
    memset(rx, 0, sizeof(*rx));
}

void
bcm5880_rx_accum_feed(const bcm5880_rx_accum_t *rx,
                      const uint8_t            *chunk,
                      size_t                    chunk_len,
                      bcm5880_rx_accum_t       *next_rx,
                      bcm5880_rx_status_t      *status)
{
    size_t new_len;

    if (rx == NULL || next_rx == NULL || status == NULL) {
        return;
    }
    if (chunk_len > 0U && chunk == NULL) {
        *next_rx = *rx;
        *status  = BCM5880_RX_ERR;
        return;
    }
    if (chunk_len > BCM5880_BULK_PKT_SIZE) {
        *next_rx = *rx;
        *status  = BCM5880_RX_ERR;
        return;
    }

    *next_rx = *rx;

    if (chunk_len == 0U) {
        if (next_rx->has_header && next_rx->received_len >= next_rx->expected_len) {
            *status = BCM5880_RX_COMPLETE;
        } else {
            *status = BCM5880_RX_ERR;
        }
        return;
    }

    if (chunk_len > BCM5880_MAX_MSG_SIZE - next_rx->received_len) {
        *status = BCM5880_RX_ERR;
        return;
    }

    memcpy(&next_rx->buf[next_rx->received_len], chunk, chunk_len);
    new_len = next_rx->received_len + chunk_len;
    next_rx->received_len = new_len;

    if (!next_rx->has_header && new_len >= BCM5880_CV_HEADER_SIZE) {
        uint32_t ver   = bcm5880_read_le32(&next_rx->buf[0x00U]);
        uint32_t total = bcm5880_read_le32(&next_rx->buf[0x04U]);

        if (ver != BCM5880_CV_MAGIC_VER ||
            total < BCM5880_CV_HEADER_SIZE ||
            total > BCM5880_MAX_MSG_SIZE) {
            *status = BCM5880_RX_ERR;
            return;
        }
        next_rx->has_header   = true;
        next_rx->expected_len = (size_t)total;
    }

    if (next_rx->has_header) {
        if (new_len >= next_rx->expected_len) {
            *status = BCM5880_RX_COMPLETE;
            return;
        }
        if (chunk_len < BCM5880_BULK_PKT_SIZE) {
            /* Short packet before reaching expected_len -> truncated frame */
            *status = BCM5880_RX_ERR;
            return;
        }
        *status = BCM5880_RX_NEED_MORE;
        return;
    }

    /* Still waiting for full 44-byte header */
    if (chunk_len < BCM5880_BULK_PKT_SIZE) {
        *status = BCM5880_RX_ERR;
        return;
    }
    *status = BCM5880_RX_NEED_MORE;
}

bool
bcm5880_intr_decode(const uint8_t *buf, size_t len, bcm5880_intr_msg_t *out)
{
    if (buf == NULL || out == NULL || len < 8U || len > BCM5880_INTR_PKT_SIZE) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    out->event_type   = buf[0];
    out->retry_reason = buf[1];
    out->quality      = buf[2];
    out->flags        = buf[3];
    out->seq_id       = bcm5880_read_le32(&buf[4]);
    out->aux_status   = (len >= 12U) ? bcm5880_read_le32(&buf[8]) : 0U;

    if (out->event_type > (uint8_t)BCM5880_INTR_CANCEL_ACK) {
        return false;
    }
    return true;
}

bool
bcm5880_template_encode(const bcm5880_template_t *tmpl,
                        uint8_t                   out_buf[BCM5880_TMPL_BLOB_SIZE])
{
    uint32_t crc;

    if (tmpl == NULL || out_buf == NULL) {
        return false;
    }

    memcpy(&out_buf[0], TMPL_MAGIC, 4U);
    bcm5880_write_le16(&out_buf[4], TMPL_FORMAT_VER);
    out_buf[6] = tmpl->finger_id;
    out_buf[7] = tmpl->flags;
    bcm5880_write_le32(&out_buf[8], tmpl->slot_id);
    memcpy(&out_buf[12], tmpl->cv_handle, BCM5880_HANDLE_LEN);
    crc = bcm5880_crc32(out_buf, 44U);
    bcm5880_write_le32(&out_buf[44], crc);
    return true;
}

bool
bcm5880_template_decode(const uint8_t       in_buf[BCM5880_TMPL_BLOB_SIZE],
                        bcm5880_template_t *out_tmpl)
{
    uint32_t expected_crc;
    uint32_t stored_crc;

    if (in_buf == NULL || out_tmpl == NULL) {
        return false;
    }
    if (memcmp(&in_buf[0], TMPL_MAGIC, 4U) != 0) {
        return false;
    }
    if (bcm5880_read_le16(&in_buf[4]) != TMPL_FORMAT_VER) {
        return false;
    }

    expected_crc = bcm5880_crc32(in_buf, 44U);
    stored_crc   = bcm5880_read_le32(&in_buf[44]);
    if (expected_crc != stored_crc) {
        return false;
    }

    memset(out_tmpl, 0, sizeof(*out_tmpl));
    out_tmpl->finger_id = in_buf[6];
    out_tmpl->flags     = in_buf[7];
    out_tmpl->slot_id   = bcm5880_read_le32(&in_buf[8]);
    memcpy(out_tmpl->cv_handle, &in_buf[12], BCM5880_HANDLE_LEN);
    out_tmpl->crc32     = stored_crc;
    return true;
}

bcm5880_err_t
bcm5880_map_cv_status(uint32_t cv_status)
{
    switch (cv_status) {
    case BCM5880_CV_OK:
        return BCM5880_ERR_NONE;
    case BCM5880_CV_ERR_INVALID_ARG:
        return BCM5880_ERR_DATA_INVALID;
    case BCM5880_CV_ERR_NOT_FOUND:
        return BCM5880_ERR_DATA_NOT_FOUND;
    case BCM5880_CV_ERR_STORAGE_FULL:
        return BCM5880_ERR_DATA_FULL;
    case BCM5880_CV_ERR_CANCELED:
        return BCM5880_ERR_CANCELED;
    case BCM5880_CV_ERR_TIMEOUT:
        return BCM5880_ERR_DEVICE_BUSY;
    case BCM5880_CV_ERR_HW_FAULT:
        return BCM5880_ERR_USB;
    default:
        return BCM5880_ERR_GENERAL;
    }
}

bcm5880_retry_t
bcm5880_map_retry_code(uint8_t hw_retry_code)
{
    switch (hw_retry_code) {
    case BCM5880_RETRY_TOO_SHORT:
        return BCM5880_RETRY_TOO_SHORT;
    case BCM5880_RETRY_TOO_FAST:
        return BCM5880_RETRY_TOO_FAST;
    case BCM5880_RETRY_CENTER_FINGER:
        return BCM5880_RETRY_CENTER_FINGER;
    case BCM5880_RETRY_REMOVE_FINGER:
        return BCM5880_RETRY_REMOVE_FINGER;
    case BCM5880_RETRY_SENSOR_DIRTY:
        return BCM5880_RETRY_SENSOR_DIRTY;
    default:
        return BCM5880_RETRY_GENERAL;
    }
}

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

#ifndef BCM5880_PROTO_H
#define BCM5880_PROTO_H

#include "bcm5880_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Portable Little-Endian Helpers */
uint16_t bcm5880_read_le16(const uint8_t *p);
uint32_t bcm5880_read_le32(const uint8_t *p);
void     bcm5880_write_le16(uint8_t *p, uint16_t v);
void     bcm5880_write_le32(uint8_t *p, uint32_t v);

/* IEEE 802.3 CRC-32 */
uint32_t bcm5880_crc32(const uint8_t *data, size_t len);

/* ControlVault Command / Response Framing (44-byte header + 4B-aligned TLV) */
void bcm5880_cv_msg_init(bcm5880_cv_msg_t *msg,
                         uint16_t          cmd_id,
                         uint32_t          session_handle,
                         uint32_t          seq_id);

bool bcm5880_cv_msg_add_u32(bcm5880_cv_msg_t *msg,
                            uint32_t          type,
                            uint32_t          value);

bool bcm5880_cv_msg_add_bytes(bcm5880_cv_msg_t *msg,
                              uint32_t          type,
                              const uint8_t    *data,
                              size_t            len);

bool bcm5880_cv_encode_cmd(const bcm5880_cv_msg_t *msg,
                           uint8_t                *out_buf,
                           size_t                  out_cap,
                           size_t                 *out_len);

bool bcm5880_cv_decode_resp(const uint8_t    *in_buf,
                            size_t            in_len,
                            bcm5880_cv_msg_t *out_msg);

const bcm5880_cv_param_t *bcm5880_cv_find_param(const bcm5880_cv_msg_t *msg,
                                                uint32_t                type);

/* USB 1.1 Full-Speed 64-byte Bulk TX Segmentation (with ZLP support) */
bool bcm5880_tx_stream_init(bcm5880_tx_stream_t    *tx,
                            const bcm5880_cv_msg_t *msg,
                            bool                    allow_zlp);

bool bcm5880_tx_slice_next(const bcm5880_tx_stream_t *tx,
                           bcm5880_tx_stream_t       *next_tx,
                           uint8_t                    out_chunk[BCM5880_BULK_PKT_SIZE],
                           size_t                    *out_chunk_len,
                           bool                      *is_done);

/* USB 1.1 Full-Speed 64-byte Bulk RX Reassembly */
void bcm5880_rx_accum_init(bcm5880_rx_accum_t *rx);

void bcm5880_rx_accum_feed(const bcm5880_rx_accum_t *rx,
                           const uint8_t            *chunk,
                           size_t                    chunk_len,
                           bcm5880_rx_accum_t       *next_rx,
                           bcm5880_rx_status_t      *status);

/* Interrupt Endpoint (0x85, 16-byte) Decoder */
bool bcm5880_intr_decode(const uint8_t      *buf,
                         size_t              len,
                         bcm5880_intr_msg_t *out);

/* Portable Template Metadata Serialization (48-byte CRC32-checked record) */
bool bcm5880_template_encode(const bcm5880_template_t *tmpl,
                             uint8_t                   out_buf[BCM5880_TMPL_BLOB_SIZE]);

bool bcm5880_template_decode(const uint8_t       in_buf[BCM5880_TMPL_BLOB_SIZE],
                             bcm5880_template_t *out_tmpl);

/* Maps ControlVault status codes to driver error / retry values */
bcm5880_err_t   bcm5880_map_cv_status(uint32_t cv_status);
bcm5880_retry_t bcm5880_map_retry_code(uint8_t hw_retry_code);

#ifdef __cplusplus
}
#endif

#endif /* BCM5880_PROTO_H */

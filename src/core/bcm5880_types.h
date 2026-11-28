/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) ControlVault Fingerprint Driver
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

#ifndef BCM5880_TYPES_H
#define BCM5880_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* USB Device & Endpoint Constants (BCM5880 / Broadcom USH / ControlVault) */
#define BCM5880_USB_VID         0x0a5cU
#define BCM5880_USB_PID_5800    0x5800U
#define BCM5880_USB_PID_5801    0x5801U
#define BCM5880_USB_PID_5802    0x5802U

#define BCM5880_USB_INTERFACE   0
#define BCM5880_EP_BULK_OUT     0x01U
#define BCM5880_EP_BULK_IN      0x81U
#define BCM5880_EP_INTR_IN      0x85U

#define BCM5880_BULK_PKT_SIZE   64U
#define BCM5880_INTR_PKT_SIZE   16U

/* ControlVault Framing Limits */
#define BCM5880_CV_MAGIC_VER    1U
#define BCM5880_CV_LIB_VER      0x00010000U
#define BCM5880_CV_HEADER_SIZE  44U
#define BCM5880_MAX_MSG_SIZE    2048U
#define BCM5880_MAX_PARAMS      8U
#define BCM5880_MAX_PARAM_LEN   512U

/* Biometric & Storage Constants */
#define BCM5880_ENROLL_STAGES   5U
#define BCM5880_HANDLE_LEN      32U
#define BCM5880_MAX_TEMPLATES   32U
#define BCM5880_TMPL_BLOB_SIZE  48U
#define BCM5880_MAX_EFFECTS     8U

/* Default USB Timeouts (ms) */
#define BCM5880_TIMEOUT_CMD_MS  5000U
#define BCM5880_TIMEOUT_INTR_MS 0U /* Infinite / cancellable wait for swipe */

/* Driver Quirk Flags */
typedef enum {
    BCM5880_QUIRK_NONE         = 0U,
    BCM5880_QUIRK_USH_BASE     = 1U << 0,
    BCM5880_QUIRK_CONTACTLESS  = 1U << 1,
    BCM5880_QUIRK_NO_ZLP       = 1U << 2
} bcm5880_quirk_t;

/* ControlVault Command IDs */
typedef enum {
    BCM5880_CMD_OPEN             = 0x0001U,
    BCM5880_CMD_CLOSE            = 0x0002U,
    BCM5880_CMD_GET_FW_INFO      = 0x0004U,
    BCM5880_CMD_CANCEL           = 0x0007U,
    BCM5880_CMD_FP_INIT          = 0x0101U,
    BCM5880_CMD_FP_ENROLL_BEGIN  = 0x0102U,
    BCM5880_CMD_FP_CAPTURE_SWIPE = 0x0103U,
    BCM5880_CMD_FP_ENROLL_COMMIT = 0x0104U,
    BCM5880_CMD_FP_VERIFY        = 0x0105U,
    BCM5880_CMD_FP_IDENTIFY      = 0x0106U,
    BCM5880_CMD_FP_LIST          = 0x0107U,
    BCM5880_CMD_FP_DELETE        = 0x0108U,
    BCM5880_CMD_FP_CLEAR         = 0x0109U
} bcm5880_cv_cmd_t;

/* ControlVault Response Status Codes (32-bit unsigned) */
typedef uint32_t bcm5880_cv_status_t;
#define BCM5880_CV_OK               0x00000000U
#define BCM5880_CV_ERR_GENERIC      0x80000001U
#define BCM5880_CV_ERR_INVALID_ARG  0x80000002U
#define BCM5880_CV_ERR_NOT_FOUND    0x80000003U
#define BCM5880_CV_ERR_NO_MATCH     0x80000004U
#define BCM5880_CV_ERR_STORAGE_FULL 0x80000005U
#define BCM5880_CV_ERR_TIMEOUT      0x80000006U
#define BCM5880_CV_ERR_CANCELED     0x80000007U
#define BCM5880_CV_ERR_SWIPE_RETRY  0x80000008U
#define BCM5880_CV_ERR_HW_FAULT     0x80000009U

/* ControlVault TLV Parameter Types */
typedef enum {
    BCM5880_PARAM_U32           = 0x0001U,
    BCM5880_PARAM_BYTES         = 0x0002U,
    BCM5880_PARAM_HANDLE        = 0x0003U,
    BCM5880_PARAM_FINGER_ID     = 0x0004U,
    BCM5880_PARAM_STAGE_INDEX   = 0x0005U,
    BCM5880_PARAM_GALLERY       = 0x0006U,
    BCM5880_PARAM_FW_INFO       = 0x0007U,
    BCM5880_PARAM_RETRY_HINT    = 0x0008U
} bcm5880_param_type_t;

/* Swipe Retry Hints (mapped to FpDeviceRetry in the shell) */
typedef enum {
    BCM5880_RETRY_NONE          = 0,
    BCM5880_RETRY_GENERAL       = 1,
    BCM5880_RETRY_TOO_SHORT     = 2,
    BCM5880_RETRY_TOO_FAST      = 3,
    BCM5880_RETRY_CENTER_FINGER = 4,
    BCM5880_RETRY_REMOVE_FINGER = 5,
    BCM5880_RETRY_SENSOR_DIRTY  = 6
} bcm5880_retry_t;

/* Driver Error Codes (mapped to FpDeviceError / G_IO_ERROR in the shell) */
typedef enum {
    BCM5880_ERR_NONE            = 0,
    BCM5880_ERR_PROTO           = 1,
    BCM5880_ERR_USB             = 2,
    BCM5880_ERR_DEVICE_BUSY     = 3,
    BCM5880_ERR_NOT_SUPPORTED   = 4,
    BCM5880_ERR_DATA_INVALID    = 5,
    BCM5880_ERR_DATA_NOT_FOUND  = 6,
    BCM5880_ERR_DATA_FULL       = 7,
    BCM5880_ERR_CANCELED        = 8,
    BCM5880_ERR_GENERAL         = 9
} bcm5880_err_t;

typedef struct {
    uint32_t type;
    uint32_t len;
    uint8_t  data[BCM5880_MAX_PARAM_LEN];
} bcm5880_cv_param_t;

typedef struct {
    uint32_t           version;
    uint16_t           cmd_id;
    uint16_t           flags;
    uint32_t           lib_version;
    uint32_t           session_handle;
    uint32_t           status;
    uint32_t           seq_id;
    uint32_t           num_params;
    bcm5880_cv_param_t params[BCM5880_MAX_PARAMS];
} bcm5880_cv_msg_t;

typedef struct {
    uint8_t buf[BCM5880_MAX_MSG_SIZE];
    size_t  total_len;
    size_t  offset;
    bool    need_zlp;
    bool    zlp_sent;
} bcm5880_tx_stream_t;

typedef struct {
    uint8_t buf[BCM5880_MAX_MSG_SIZE];
    size_t  received_len;
    size_t  expected_len;
    bool    has_header;
} bcm5880_rx_accum_t;

typedef enum {
    BCM5880_RX_NEED_MORE = 0,
    BCM5880_RX_COMPLETE  = 1,
    BCM5880_RX_ERR       = 2
} bcm5880_rx_status_t;

typedef enum {
    BCM5880_INTR_IDLE           = 0x00U,
    BCM5880_INTR_FINGER_PRESENT = 0x01U,
    BCM5880_INTR_SWIPE_GOOD     = 0x02U,
    BCM5880_INTR_SWIPE_RETRY    = 0x03U,
    BCM5880_INTR_SENSOR_FAULT   = 0x04U,
    BCM5880_INTR_CANCEL_ACK     = 0x05U
} bcm5880_intr_type_t;

typedef struct {
    uint8_t             event_type;
    uint8_t             retry_reason;
    uint8_t             quality;
    uint8_t             flags;
    uint32_t            seq_id;
    uint32_t            aux_status;
} bcm5880_intr_msg_t;

typedef struct {
    uint8_t  finger_id;
    uint8_t  flags;
    uint32_t slot_id;
    uint8_t  cv_handle[BCM5880_HANDLE_LEN];
    uint32_t crc32;
} bcm5880_template_t;

typedef enum {
    BCM5880_PHASE_IDLE = 0,
    BCM5880_PHASE_PROBE,
    BCM5880_PHASE_OPEN_CLAIM,
    BCM5880_PHASE_OPEN_SESSION,
    BCM5880_PHASE_OPEN_FP_INIT,
    BCM5880_PHASE_CLOSE_SESSION,
    BCM5880_PHASE_CLOSE_RELEASE,
    BCM5880_PHASE_ENROLL_BEGIN,
    BCM5880_PHASE_ENROLL_WAIT_INTR,
    BCM5880_PHASE_ENROLL_CAPTURE,
    BCM5880_PHASE_ENROLL_COMMIT,
    BCM5880_PHASE_VERIFY_WAIT_INTR,
    BCM5880_PHASE_VERIFY_EXEC,
    BCM5880_PHASE_IDENTIFY_WAIT_INTR,
    BCM5880_PHASE_IDENTIFY_EXEC,
    BCM5880_PHASE_LIST,
    BCM5880_PHASE_DELETE,
    BCM5880_PHASE_CLEAR,
    BCM5880_PHASE_CANCELING
} bcm5880_phase_t;

typedef enum {
    BCM5880_IO_NONE = 0,
    BCM5880_IO_TX   = 1,
    BCM5880_IO_RX   = 2
} bcm5880_io_dir_t;

typedef struct {
    bcm5880_phase_t    phase;
    bcm5880_phase_t    cancel_origin;
    bcm5880_io_dir_t   io_dir;
    uint32_t           quirks;
    bool               is_open;
    uint32_t           session_handle;
    uint32_t           next_seq_id;
    uint16_t           fw_major;
    uint16_t           fw_minor;
    uint32_t           hw_rev;

    /* Active enroll/verify/identify context */
    uint8_t            enroll_finger_id;
    uint32_t           enroll_slot_hint;
    uint32_t           enroll_stage;
    bcm5880_template_t verify_target;
    bcm5880_template_t gallery[BCM5880_MAX_TEMPLATES];
    size_t             gallery_count;
    bcm5880_template_t delete_target;

    /* Multi-chunk USB framing buffers */
    bcm5880_tx_stream_t tx;
    bcm5880_rx_accum_t  rx;
} bcm5880_state_t;

typedef enum {
    BCM5880_EV_PROBE = 0,
    BCM5880_EV_OPEN,
    BCM5880_EV_CLOSE,
    BCM5880_EV_ENROLL_START,
    BCM5880_EV_VERIFY_START,
    BCM5880_EV_IDENTIFY_START,
    BCM5880_EV_LIST_START,
    BCM5880_EV_DELETE_START,
    BCM5880_EV_CLEAR_START,
    BCM5880_EV_CANCEL,
    BCM5880_EV_USB_CLAIM_DONE,
    BCM5880_EV_USB_RELEASE_DONE,
    BCM5880_EV_USB_BULK_OUT_DONE,
    BCM5880_EV_USB_BULK_IN_DONE,
    BCM5880_EV_USB_INTR_IN_DONE,
    BCM5880_EV_TIMEOUT
} bcm5880_event_kind_t;

typedef struct {
    bcm5880_event_kind_t kind;
    union {
        struct {
            uint8_t  finger_id;
            uint32_t slot_hint;
        } enroll_start;
        struct {
            bcm5880_template_t target;
        } verify_start;
        struct {
            bcm5880_template_t gallery[BCM5880_MAX_TEMPLATES];
            size_t             count;
        } identify_start;
        struct {
            bcm5880_template_t target;
        } delete_start;
        struct {
            bool          ok;
            bcm5880_err_t err;
        } usb_iface;
        struct {
            bool          ok;
            bcm5880_err_t err;
            size_t        transferred;
        } bulk_out;
        struct {
            bool          ok;
            bcm5880_err_t err;
            uint8_t       data[BCM5880_BULK_PKT_SIZE];
            size_t        len;
        } bulk_in;
        struct {
            bool          ok;
            bcm5880_err_t err;
            uint8_t       data[BCM5880_INTR_PKT_SIZE];
            size_t        len;
        } intr_in;
    } u;
} bcm5880_event_t;

typedef enum {
    BCM5880_EFF_USB_CLAIM_IFACE = 0,
    BCM5880_EFF_USB_RELEASE_IFACE,
    BCM5880_EFF_USB_BULK_OUT,
    BCM5880_EFF_USB_BULK_IN,
    BCM5880_EFF_USB_INTR_IN,
    BCM5880_EFF_SET_DEVICE_META,
    BCM5880_EFF_PROBE_COMPLETE,
    BCM5880_EFF_OPEN_COMPLETE,
    BCM5880_EFF_CLOSE_COMPLETE,
    BCM5880_EFF_ENROLL_PROGRESS,
    BCM5880_EFF_ENROLL_COMPLETE,
    BCM5880_EFF_VERIFY_REPORT,
    BCM5880_EFF_VERIFY_COMPLETE,
    BCM5880_EFF_IDENTIFY_REPORT,
    BCM5880_EFF_IDENTIFY_COMPLETE,
    BCM5880_EFF_LIST_COMPLETE,
    BCM5880_EFF_DELETE_COMPLETE,
    BCM5880_EFF_CLEAR_COMPLETE
} bcm5880_effect_kind_t;

typedef struct {
    bcm5880_effect_kind_t kind;
    union {
        struct {
            int iface;
        } usb_iface;
        struct {
            uint8_t  ep;
            uint8_t  data[BCM5880_BULK_PKT_SIZE];
            size_t   len;
            uint32_t timeout_ms;
        } bulk_out;
        struct {
            uint8_t  ep;
            size_t   max_len;
            uint32_t timeout_ms;
        } bulk_in;
        struct {
            uint8_t  ep;
            size_t   max_len;
            uint32_t timeout_ms;
        } intr_in;
        struct {
            uint16_t fw_major;
            uint16_t fw_minor;
            uint32_t hw_rev;
        } meta;
        struct {
            bool          ok;
            bcm5880_err_t err;
            uint16_t      fw_major;
            uint16_t      fw_minor;
        } probe_done;
        struct {
            bool          ok;
            bcm5880_err_t err;
        } status_done;
        struct {
            uint32_t        stage;
            uint32_t        total_stages;
            bcm5880_retry_t retry;
        } enroll_progress;
        struct {
            bool               ok;
            bcm5880_err_t      err;
            bcm5880_template_t tmpl;
        } enroll_done;
        struct {
            bool            matched;
            bcm5880_retry_t retry;
            bcm5880_err_t   err;
            size_t          matched_idx;
        } match_report;
        struct {
            bool               ok;
            bcm5880_err_t      err;
            bcm5880_template_t templates[BCM5880_MAX_TEMPLATES];
            size_t             count;
        } list_done;
    } u;
} bcm5880_effect_t;

typedef struct {
    size_t           count;
    bcm5880_effect_t items[BCM5880_MAX_EFFECTS];
} bcm5880_effect_list_t;

#ifdef __cplusplus
}
#endif

#endif /* BCM5880_TYPES_H */

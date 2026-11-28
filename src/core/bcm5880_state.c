/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) Pure Biometric State Machine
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

#include "bcm5880_state.h"
#include "bcm5880_proto.h"

#include <string.h>

static void
push_effect(bcm5880_effect_list_t *effects, const bcm5880_effect_t *eff)
{
    if (effects->count < BCM5880_MAX_EFFECTS) {
        effects->items[effects->count] = *eff;
        effects->count++;
    }
}

static void
emit_claim_iface(bcm5880_effect_list_t *effects, int iface)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind              = BCM5880_EFF_USB_CLAIM_IFACE;
    e.u.usb_iface.iface = iface;
    push_effect(effects, &e);
}

static void
emit_release_iface(bcm5880_effect_list_t *effects, int iface)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind              = BCM5880_EFF_USB_RELEASE_IFACE;
    e.u.usb_iface.iface = iface;
    push_effect(effects, &e);
}

static void
emit_bulk_in(bcm5880_effect_list_t *effects)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind                  = BCM5880_EFF_USB_BULK_IN;
    e.u.bulk_in.ep          = BCM5880_EP_BULK_IN;
    e.u.bulk_in.max_len     = BCM5880_BULK_PKT_SIZE;
    e.u.bulk_in.timeout_ms  = BCM5880_TIMEOUT_CMD_MS;
    push_effect(effects, &e);
}

static void
emit_intr_in(bcm5880_effect_list_t *effects)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind                 = BCM5880_EFF_USB_INTR_IN;
    e.u.intr_in.ep         = BCM5880_EP_INTR_IN;
    e.u.intr_in.max_len    = BCM5880_INTR_PKT_SIZE;
    e.u.intr_in.timeout_ms = BCM5880_TIMEOUT_INTR_MS;
    push_effect(effects, &e);
}

static void
emit_status_complete(bcm5880_effect_list_t *effects,
                     bcm5880_effect_kind_t  kind,
                     bool                   ok,
                     bcm5880_err_t          err)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind               = kind;
    e.u.status_done.ok   = ok;
    e.u.status_done.err  = err;
    push_effect(effects, &e);
}

static void
emit_probe_complete(bcm5880_effect_list_t *effects,
                    bool                   ok,
                    bcm5880_err_t          err,
                    uint16_t               fw_major,
                    uint16_t               fw_minor)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind                   = BCM5880_EFF_PROBE_COMPLETE;
    e.u.probe_done.ok        = ok;
    e.u.probe_done.err       = err;
    e.u.probe_done.fw_major  = fw_major;
    e.u.probe_done.fw_minor  = fw_minor;
    push_effect(effects, &e);
}

static void
emit_enroll_progress(bcm5880_effect_list_t *effects,
                     uint32_t               stage,
                     bcm5880_retry_t        retry)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind                          = BCM5880_EFF_ENROLL_PROGRESS;
    e.u.enroll_progress.stage       = stage;
    e.u.enroll_progress.total_stages = BCM5880_ENROLL_STAGES;
    e.u.enroll_progress.retry       = retry;
    push_effect(effects, &e);
}

static void
emit_enroll_complete(bcm5880_effect_list_t    *effects,
                     bool                      ok,
                     bcm5880_err_t             err,
                     const bcm5880_template_t *tmpl)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind               = BCM5880_EFF_ENROLL_COMPLETE;
    e.u.enroll_done.ok   = ok;
    e.u.enroll_done.err  = err;
    if (tmpl != NULL) {
        e.u.enroll_done.tmpl = *tmpl;
    }
    push_effect(effects, &e);
}

static void
emit_match_report(bcm5880_effect_list_t *effects,
                  bcm5880_effect_kind_t  kind,
                  bool                   matched,
                  bcm5880_retry_t        retry,
                  bcm5880_err_t          err,
                  size_t                 matched_idx)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind                       = kind;
    e.u.match_report.matched     = matched;
    e.u.match_report.retry       = retry;
    e.u.match_report.err         = err;
    e.u.match_report.matched_idx = matched_idx;
    push_effect(effects, &e);
}

static void
emit_list_complete(bcm5880_effect_list_t    *effects,
                   bool                      ok,
                   bcm5880_err_t             err,
                   const bcm5880_template_t *templates,
                   size_t                    count)
{
    bcm5880_effect_t e;
    memset(&e, 0, sizeof(e));
    e.kind             = BCM5880_EFF_LIST_COMPLETE;
    e.u.list_done.ok   = ok;
    e.u.list_done.err  = err;
    e.u.list_done.count = (count <= BCM5880_MAX_TEMPLATES) ? count : BCM5880_MAX_TEMPLATES;
    if (templates != NULL && e.u.list_done.count > 0U) {
        memcpy(e.u.list_done.templates,
               templates,
               e.u.list_done.count * sizeof(bcm5880_template_t));
    }
    push_effect(effects, &e);
}

static bool
start_cv_tx(bcm5880_state_t        *next,
            bcm5880_effect_list_t  *effects,
            const bcm5880_cv_msg_t *msg)
{
    bcm5880_tx_stream_t next_tx;
    bcm5880_effect_t    e;
    size_t              chunk_len = 0U;
    bool                is_done   = false;
    bool                allow_zlp = (next->quirks & BCM5880_QUIRK_NO_ZLP) == 0U;

    if (!bcm5880_tx_stream_init(&next->tx, msg, allow_zlp)) {
        return false;
    }
    bcm5880_rx_accum_init(&next->rx);

    memset(&e, 0, sizeof(e));
    if (!bcm5880_tx_slice_next(&next->tx,
                               &next_tx,
                               e.u.bulk_out.data,
                               &chunk_len,
                               &is_done)) {
        return false;
    }

    next->tx               = next_tx;
    next->io_dir           = BCM5880_IO_TX;
    e.kind                 = BCM5880_EFF_USB_BULK_OUT;
    e.u.bulk_out.ep        = BCM5880_EP_BULK_OUT;
    e.u.bulk_out.len       = chunk_len;
    e.u.bulk_out.timeout_ms = BCM5880_TIMEOUT_CMD_MS;
    push_effect(effects, &e);
    return true;
}

static void
fail_active_phase(bcm5880_state_t       *next,
                  bcm5880_effect_list_t *effects,
                  bcm5880_phase_t        phase,
                  bcm5880_err_t          err)
{
    next->io_dir = BCM5880_IO_NONE;
    switch (phase) {
    case BCM5880_PHASE_PROBE:
        next->phase = BCM5880_PHASE_IDLE;
        emit_release_iface(effects, BCM5880_USB_INTERFACE);
        emit_probe_complete(effects, false, err, 0U, 0U);
        break;
    case BCM5880_PHASE_OPEN_CLAIM:
        next->phase = BCM5880_PHASE_IDLE;
        emit_status_complete(effects, BCM5880_EFF_OPEN_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_OPEN_SESSION:
    case BCM5880_PHASE_OPEN_FP_INIT:
        next->phase = BCM5880_PHASE_IDLE;
        emit_release_iface(effects, BCM5880_USB_INTERFACE);
        emit_status_complete(effects, BCM5880_EFF_OPEN_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_CLOSE_SESSION:
        next->phase = BCM5880_PHASE_CLOSE_RELEASE;
        emit_release_iface(effects, BCM5880_USB_INTERFACE);
        break;
    case BCM5880_PHASE_CLOSE_RELEASE:
        next->phase   = BCM5880_PHASE_IDLE;
        next->is_open = false;
        emit_status_complete(effects, BCM5880_EFF_CLOSE_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_ENROLL_BEGIN:
    case BCM5880_PHASE_ENROLL_WAIT_INTR:
    case BCM5880_PHASE_ENROLL_CAPTURE:
    case BCM5880_PHASE_ENROLL_COMMIT:
        next->phase = BCM5880_PHASE_IDLE;
        emit_enroll_complete(effects, false, err, NULL);
        break;
    case BCM5880_PHASE_VERIFY_WAIT_INTR:
    case BCM5880_PHASE_VERIFY_EXEC:
        next->phase = BCM5880_PHASE_IDLE;
        emit_status_complete(effects, BCM5880_EFF_VERIFY_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_IDENTIFY_WAIT_INTR:
    case BCM5880_PHASE_IDENTIFY_EXEC:
        next->phase = BCM5880_PHASE_IDLE;
        emit_status_complete(effects, BCM5880_EFF_IDENTIFY_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_LIST:
        next->phase = BCM5880_PHASE_IDLE;
        emit_list_complete(effects, false, err, NULL, 0U);
        break;
    case BCM5880_PHASE_DELETE:
        next->phase = BCM5880_PHASE_IDLE;
        emit_status_complete(effects, BCM5880_EFF_DELETE_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_CLEAR:
        next->phase = BCM5880_PHASE_IDLE;
        emit_status_complete(effects, BCM5880_EFF_CLEAR_COMPLETE, false, err);
        break;
    case BCM5880_PHASE_CANCELING:
        next->phase = BCM5880_PHASE_IDLE;
        fail_active_phase(next, effects, next->cancel_origin, BCM5880_ERR_CANCELED);
        break;
    default:
        next->phase = BCM5880_PHASE_IDLE;
        break;
    }
}

static uint32_t
next_seq(bcm5880_state_t *s)
{
    uint32_t seq = s->next_seq_id;
    s->next_seq_id = (seq == UINT32_MAX) ? 1U : (seq + 1U);
    return seq;
}

static void
send_simple_cmd(bcm5880_state_t       *next,
                bcm5880_effect_list_t *effects,
                uint16_t               cmd_id,
                bcm5880_phase_t        target_phase)
{
    bcm5880_cv_msg_t msg;
    bcm5880_cv_msg_init(&msg, cmd_id, next->session_handle, next_seq(next));
    next->phase = target_phase;
    if (!start_cv_tx(next, effects, &msg)) {
        fail_active_phase(next, effects, target_phase, BCM5880_ERR_PROTO);
    }
}

static void
send_capture_swipe(bcm5880_state_t *next, bcm5880_effect_list_t *effects)
{
    bcm5880_cv_msg_t msg;
    bcm5880_cv_msg_init(&msg,
                        BCM5880_CMD_FP_CAPTURE_SWIPE,
                        next->session_handle,
                        next_seq(next));
    bcm5880_cv_msg_add_u32(&msg, BCM5880_PARAM_STAGE_INDEX, next->enroll_stage);
    next->phase = BCM5880_PHASE_ENROLL_CAPTURE;
    if (!start_cv_tx(next, effects, &msg)) {
        fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_CAPTURE, BCM5880_ERR_PROTO);
    }
}

static void
send_verify_cmd(bcm5880_state_t *next, bcm5880_effect_list_t *effects)
{
    bcm5880_cv_msg_t msg;
    bcm5880_cv_msg_init(&msg,
                        BCM5880_CMD_FP_VERIFY,
                        next->session_handle,
                        next_seq(next));
    bcm5880_cv_msg_add_bytes(&msg,
                             BCM5880_PARAM_HANDLE,
                             next->verify_target.cv_handle,
                             BCM5880_HANDLE_LEN);
    next->phase = BCM5880_PHASE_VERIFY_EXEC;
    if (!start_cv_tx(next, effects, &msg)) {
        fail_active_phase(next, effects, BCM5880_PHASE_VERIFY_EXEC, BCM5880_ERR_PROTO);
    }
}

static void
send_identify_cmd(bcm5880_state_t *next, bcm5880_effect_list_t *effects)
{
    bcm5880_cv_msg_t msg;
    uint8_t          gallery_buf[BCM5880_MAX_PARAM_LEN];
    size_t           count;
    size_t           i;
    size_t           max_fit = BCM5880_MAX_PARAM_LEN / BCM5880_HANDLE_LEN;

    bcm5880_cv_msg_init(&msg,
                        BCM5880_CMD_FP_IDENTIFY,
                        next->session_handle,
                        next_seq(next));

    count = next->gallery_count;
    if (count > max_fit) {
        count = max_fit;
    }
    for (i = 0U; i < count; i++) {
        memcpy(&gallery_buf[i * BCM5880_HANDLE_LEN],
               next->gallery[i].cv_handle,
               BCM5880_HANDLE_LEN);
    }
    bcm5880_cv_msg_add_u32(&msg, BCM5880_PARAM_U32, (uint32_t)count);
    if (count > 0U) {
        bcm5880_cv_msg_add_bytes(&msg,
                                 BCM5880_PARAM_GALLERY,
                                 gallery_buf,
                                 count * BCM5880_HANDLE_LEN);
    }

    next->phase = BCM5880_PHASE_IDENTIFY_EXEC;
    if (!start_cv_tx(next, effects, &msg)) {
        fail_active_phase(next, effects, BCM5880_PHASE_IDENTIFY_EXEC, BCM5880_ERR_PROTO);
    }
}

static bool
parse_handle_param(const bcm5880_cv_msg_t *resp, uint8_t out_handle[BCM5880_HANDLE_LEN])
{
    const bcm5880_cv_param_t *p = bcm5880_cv_find_param(resp, BCM5880_PARAM_HANDLE);
    if (p == NULL || p->len < BCM5880_HANDLE_LEN) {
        return false;
    }
    memcpy(out_handle, p->data, BCM5880_HANDLE_LEN);
    return true;
}

static int
find_handle_in_gallery(const bcm5880_state_t *s,
                       const uint8_t          handle[BCM5880_HANDLE_LEN])
{
    size_t i;
    for (i = 0U; i < s->gallery_count && i < BCM5880_MAX_TEMPLATES; i++) {
        if (memcmp(s->gallery[i].cv_handle, handle, BCM5880_HANDLE_LEN) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void
handle_cv_response(bcm5880_state_t        *next,
                   bcm5880_effect_list_t  *effects,
                   const bcm5880_cv_msg_t *resp)
{
    switch (next->phase) {
    case BCM5880_PHASE_PROBE: {
        const bcm5880_cv_param_t *fw;
        bcm5880_effect_t          meta;

        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_PROBE,
                              bcm5880_map_cv_status(resp->status));
            return;
        }

        fw = bcm5880_cv_find_param(resp, BCM5880_PARAM_FW_INFO);
        if (fw != NULL && fw->len >= 8U) {
            next->fw_major = bcm5880_read_le16(&fw->data[0]);
            next->fw_minor = bcm5880_read_le16(&fw->data[2]);
            next->hw_rev   = bcm5880_read_le32(&fw->data[4]);
        } else {
            next->fw_major = 1U;
            next->fw_minor = 0U;
            next->hw_rev   = 0x5880U;
        }

        memset(&meta, 0, sizeof(meta));
        meta.kind          = BCM5880_EFF_SET_DEVICE_META;
        meta.u.meta.fw_major = next->fw_major;
        meta.u.meta.fw_minor = next->fw_minor;
        meta.u.meta.hw_rev   = next->hw_rev;
        push_effect(effects, &meta);

        next->phase = BCM5880_PHASE_IDLE;
        emit_release_iface(effects, BCM5880_USB_INTERFACE);
        emit_probe_complete(effects, true, BCM5880_ERR_NONE,
                            next->fw_major, next->fw_minor);
        break;
    }

    case BCM5880_PHASE_OPEN_SESSION: {
        const bcm5880_cv_param_t *sess;
        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_OPEN_SESSION,
                              bcm5880_map_cv_status(resp->status));
            return;
        }
        sess = bcm5880_cv_find_param(resp, BCM5880_PARAM_U32);
        next->session_handle = (sess != NULL && sess->len >= 4U)
                                   ? bcm5880_read_le32(sess->data)
                                   : resp->session_handle;
        if (next->session_handle == 0U) {
            next->session_handle = 1U;
        }
        send_simple_cmd(next, effects, BCM5880_CMD_FP_INIT, BCM5880_PHASE_OPEN_FP_INIT);
        break;
    }

    case BCM5880_PHASE_OPEN_FP_INIT:
        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_OPEN_FP_INIT,
                              bcm5880_map_cv_status(resp->status));
            return;
        }
        next->is_open = true;
        next->phase   = BCM5880_PHASE_IDLE;
        emit_status_complete(effects, BCM5880_EFF_OPEN_COMPLETE, true, BCM5880_ERR_NONE);
        break;

    case BCM5880_PHASE_CLOSE_SESSION:
        next->session_handle = 0U;
        next->phase          = BCM5880_PHASE_CLOSE_RELEASE;
        emit_release_iface(effects, BCM5880_USB_INTERFACE);
        break;

    case BCM5880_PHASE_ENROLL_BEGIN:
        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_BEGIN,
                              bcm5880_map_cv_status(resp->status));
            return;
        }
        next->enroll_stage = 0U;
        next->phase        = BCM5880_PHASE_ENROLL_WAIT_INTR;
        emit_intr_in(effects);
        break;

    case BCM5880_PHASE_ENROLL_CAPTURE:
        if (resp->status == BCM5880_CV_ERR_SWIPE_RETRY) {
            const bcm5880_cv_param_t *rp = bcm5880_cv_find_param(resp, BCM5880_PARAM_RETRY_HINT);
            uint8_t code = (rp != NULL && rp->len >= 1U) ? rp->data[0] : (uint8_t)BCM5880_RETRY_GENERAL;
            emit_enroll_progress(effects, next->enroll_stage, bcm5880_map_retry_code(code));
            next->phase = BCM5880_PHASE_ENROLL_WAIT_INTR;
            emit_intr_in(effects);
            return;
        }
        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_CAPTURE,
                              bcm5880_map_cv_status(resp->status));
            return;
        }

        next->enroll_stage++;
        emit_enroll_progress(effects, next->enroll_stage, BCM5880_RETRY_NONE);

        if (next->enroll_stage < BCM5880_ENROLL_STAGES) {
            next->phase = BCM5880_PHASE_ENROLL_WAIT_INTR;
            emit_intr_in(effects);
        } else {
            bcm5880_cv_msg_t commit_msg;
            bcm5880_cv_msg_init(&commit_msg,
                                BCM5880_CMD_FP_ENROLL_COMMIT,
                                next->session_handle,
                                next_seq(next));
            bcm5880_cv_msg_add_u32(&commit_msg,
                                   BCM5880_PARAM_FINGER_ID,
                                   (uint32_t)next->enroll_finger_id);
            next->phase = BCM5880_PHASE_ENROLL_COMMIT;
            if (!start_cv_tx(next, effects, &commit_msg)) {
                fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_COMMIT, BCM5880_ERR_PROTO);
            }
        }
        break;

    case BCM5880_PHASE_ENROLL_COMMIT: {
        bcm5880_template_t        tmpl;
        uint8_t                   blob[BCM5880_TMPL_BLOB_SIZE];
        const bcm5880_cv_param_t *slot_p;

        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_COMMIT,
                              bcm5880_map_cv_status(resp->status));
            return;
        }

        memset(&tmpl, 0, sizeof(tmpl));
        if (!parse_handle_param(resp, tmpl.cv_handle)) {
            fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_COMMIT,
                              BCM5880_ERR_PROTO);
            return;
        }
        slot_p = bcm5880_cv_find_param(resp, BCM5880_PARAM_U32);
        tmpl.finger_id = next->enroll_finger_id;
        tmpl.flags     = 0U;
        tmpl.slot_id   = (slot_p != NULL && slot_p->len >= 4U)
                             ? bcm5880_read_le32(slot_p->data)
                             : next->enroll_slot_hint;
        /* Compute deterministic template checksum via encoder */
        bcm5880_template_encode(&tmpl, blob);
        tmpl.crc32 = bcm5880_read_le32(&blob[44]);

        next->phase = BCM5880_PHASE_IDLE;
        emit_enroll_complete(effects, true, BCM5880_ERR_NONE, &tmpl);
        break;
    }

    case BCM5880_PHASE_VERIFY_EXEC:
        if (resp->status == BCM5880_CV_OK) {
            emit_match_report(effects, BCM5880_EFF_VERIFY_REPORT,
                              true, BCM5880_RETRY_NONE, BCM5880_ERR_NONE, 0U);
            next->phase = BCM5880_PHASE_IDLE;
            emit_status_complete(effects, BCM5880_EFF_VERIFY_COMPLETE,
                                 true, BCM5880_ERR_NONE);
        } else if (resp->status == BCM5880_CV_ERR_NO_MATCH) {
            emit_match_report(effects, BCM5880_EFF_VERIFY_REPORT,
                              false, BCM5880_RETRY_NONE, BCM5880_ERR_NONE, 0U);
            next->phase = BCM5880_PHASE_IDLE;
            emit_status_complete(effects, BCM5880_EFF_VERIFY_COMPLETE,
                                 true, BCM5880_ERR_NONE);
        } else if (resp->status == BCM5880_CV_ERR_SWIPE_RETRY) {
            const bcm5880_cv_param_t *rp = bcm5880_cv_find_param(resp, BCM5880_PARAM_RETRY_HINT);
            uint8_t code = (rp != NULL && rp->len >= 1U) ? rp->data[0] : (uint8_t)BCM5880_RETRY_GENERAL;
            emit_match_report(effects, BCM5880_EFF_VERIFY_REPORT,
                              false, bcm5880_map_retry_code(code), BCM5880_ERR_NONE, 0U);
            next->phase = BCM5880_PHASE_VERIFY_WAIT_INTR;
            emit_intr_in(effects);
        } else {
            fail_active_phase(next, effects, BCM5880_PHASE_VERIFY_EXEC,
                              bcm5880_map_cv_status(resp->status));
        }
        break;

    case BCM5880_PHASE_IDENTIFY_EXEC:
        if (resp->status == BCM5880_CV_OK) {
            uint8_t handle[BCM5880_HANDLE_LEN];
            int     idx;

            if (!parse_handle_param(resp, handle)) {
                fail_active_phase(next, effects, BCM5880_PHASE_IDENTIFY_EXEC,
                                  BCM5880_ERR_PROTO);
                return;
            }
            idx = find_handle_in_gallery(next, handle);
            if (idx >= 0) {
                emit_match_report(effects, BCM5880_EFF_IDENTIFY_REPORT,
                                  true, BCM5880_RETRY_NONE, BCM5880_ERR_NONE, (size_t)idx);
            } else {
                emit_match_report(effects, BCM5880_EFF_IDENTIFY_REPORT,
                                  false, BCM5880_RETRY_NONE, BCM5880_ERR_NONE, 0U);
            }
            next->phase = BCM5880_PHASE_IDLE;
            emit_status_complete(effects, BCM5880_EFF_IDENTIFY_COMPLETE,
                                 true, BCM5880_ERR_NONE);
        } else if (resp->status == BCM5880_CV_ERR_NO_MATCH) {
            emit_match_report(effects, BCM5880_EFF_IDENTIFY_REPORT,
                              false, BCM5880_RETRY_NONE, BCM5880_ERR_NONE, 0U);
            next->phase = BCM5880_PHASE_IDLE;
            emit_status_complete(effects, BCM5880_EFF_IDENTIFY_COMPLETE,
                                 true, BCM5880_ERR_NONE);
        } else if (resp->status == BCM5880_CV_ERR_SWIPE_RETRY) {
            const bcm5880_cv_param_t *rp = bcm5880_cv_find_param(resp, BCM5880_PARAM_RETRY_HINT);
            uint8_t code = (rp != NULL && rp->len >= 1U) ? rp->data[0] : (uint8_t)BCM5880_RETRY_GENERAL;
            emit_match_report(effects, BCM5880_EFF_IDENTIFY_REPORT,
                              false, bcm5880_map_retry_code(code), BCM5880_ERR_NONE, 0U);
            next->phase = BCM5880_PHASE_IDENTIFY_WAIT_INTR;
            emit_intr_in(effects);
        } else {
            fail_active_phase(next, effects, BCM5880_PHASE_IDENTIFY_EXEC,
                              bcm5880_map_cv_status(resp->status));
        }
        break;

    case BCM5880_PHASE_LIST: {
        bcm5880_template_t        list[BCM5880_MAX_TEMPLATES];
        const bcm5880_cv_param_t *gp;
        size_t                    count = 0U;
        size_t                    i;

        if (resp->status != BCM5880_CV_OK) {
            fail_active_phase(next, effects, BCM5880_PHASE_LIST,
                              bcm5880_map_cv_status(resp->status));
            return;
        }

        memset(list, 0, sizeof(list));
        gp = bcm5880_cv_find_param(resp, BCM5880_PARAM_GALLERY);
        if (gp != NULL && gp->len > 0U) {
            /* Packed 36-byte entries: [u8 finger_id][u8 flags][u16 reserved][32B cv_handle] */
            size_t rec_size = 36U;
            size_t n_rec    = gp->len / rec_size;
            if ((gp->len % rec_size) != 0U) {
                fail_active_phase(next, effects, BCM5880_PHASE_LIST, BCM5880_ERR_PROTO);
                return;
            }
            count = (n_rec <= BCM5880_MAX_TEMPLATES) ? n_rec : BCM5880_MAX_TEMPLATES;
            for (i = 0U; i < count; i++) {
                const uint8_t *r = &gp->data[i * rec_size];
                uint8_t        blob[BCM5880_TMPL_BLOB_SIZE];
                list[i].finger_id = r[0];
                list[i].flags     = r[1];
                list[i].slot_id   = (uint32_t)i;
                memcpy(list[i].cv_handle, &r[4], BCM5880_HANDLE_LEN);
                bcm5880_template_encode(&list[i], blob);
                list[i].crc32 = bcm5880_read_le32(&blob[44]);
            }
        }

        next->phase = BCM5880_PHASE_IDLE;
        emit_list_complete(effects, true, BCM5880_ERR_NONE, list, count);
        break;
    }

    case BCM5880_PHASE_DELETE:
        next->phase = BCM5880_PHASE_IDLE;
        if (resp->status == BCM5880_CV_OK) {
            emit_status_complete(effects, BCM5880_EFF_DELETE_COMPLETE,
                                 true, BCM5880_ERR_NONE);
        } else {
            emit_status_complete(effects, BCM5880_EFF_DELETE_COMPLETE,
                                 false, bcm5880_map_cv_status(resp->status));
        }
        break;

    case BCM5880_PHASE_CLEAR:
        next->phase = BCM5880_PHASE_IDLE;
        if (resp->status == BCM5880_CV_OK) {
            emit_status_complete(effects, BCM5880_EFF_CLEAR_COMPLETE,
                                 true, BCM5880_ERR_NONE);
        } else {
            emit_status_complete(effects, BCM5880_EFF_CLEAR_COMPLETE,
                                 false, bcm5880_map_cv_status(resp->status));
        }
        break;

    case BCM5880_PHASE_CANCELING: {
        bcm5880_phase_t orig = next->cancel_origin;
        next->phase         = BCM5880_PHASE_IDLE;
        next->cancel_origin = BCM5880_PHASE_IDLE;
        fail_active_phase(next, effects, orig, BCM5880_ERR_CANCELED);
        break;
    }

    default:
        next->phase = BCM5880_PHASE_IDLE;
        break;
    }
}

static void
handle_intr_event(bcm5880_state_t       *next,
                  bcm5880_effect_list_t *effects,
                  const uint8_t         *data,
                  size_t                 len)
{
    bcm5880_intr_msg_t intr;

    if (!bcm5880_intr_decode(data, len, &intr)) {
        fail_active_phase(next, effects, next->phase, BCM5880_ERR_PROTO);
        return;
    }

    if (intr.event_type == BCM5880_INTR_CANCEL_ACK) {
        fail_active_phase(next, effects, next->phase, BCM5880_ERR_CANCELED);
        return;
    }

    if (intr.event_type == BCM5880_INTR_SENSOR_FAULT) {
        fail_active_phase(next, effects, next->phase, BCM5880_ERR_USB);
        return;
    }

    if (intr.event_type == BCM5880_INTR_IDLE ||
        intr.event_type == BCM5880_INTR_FINGER_PRESENT) {
        /* Still waiting for actual swipe completion */
        emit_intr_in(effects);
        return;
    }

    if (intr.event_type == BCM5880_INTR_SWIPE_RETRY) {
        bcm5880_retry_t retry = bcm5880_map_retry_code(intr.retry_reason);
        if (next->phase == BCM5880_PHASE_ENROLL_WAIT_INTR) {
            emit_enroll_progress(effects, next->enroll_stage, retry);
        } else if (next->phase == BCM5880_PHASE_VERIFY_WAIT_INTR) {
            emit_match_report(effects, BCM5880_EFF_VERIFY_REPORT,
                              false, retry, BCM5880_ERR_NONE, 0U);
        } else if (next->phase == BCM5880_PHASE_IDENTIFY_WAIT_INTR) {
            emit_match_report(effects, BCM5880_EFF_IDENTIFY_REPORT,
                              false, retry, BCM5880_ERR_NONE, 0U);
        }
        emit_intr_in(effects);
        return;
    }

    /* BCM5880_INTR_SWIPE_GOOD */
    if (next->phase == BCM5880_PHASE_ENROLL_WAIT_INTR) {
        send_capture_swipe(next, effects);
    } else if (next->phase == BCM5880_PHASE_VERIFY_WAIT_INTR) {
        send_verify_cmd(next, effects);
    } else if (next->phase == BCM5880_PHASE_IDENTIFY_WAIT_INTR) {
        send_identify_cmd(next, effects);
    } else {
        fail_active_phase(next, effects, next->phase, BCM5880_ERR_PROTO);
    }
}

void
bcm5880_state_init(bcm5880_state_t *state, uint32_t quirks)
{
    if (state == NULL) {
        return;
    }
    memset(state, 0, sizeof(*state));
    state->phase       = BCM5880_PHASE_IDLE;
    state->quirks      = quirks;
    state->next_seq_id = 1U;
}

void
bcm5880_step(const bcm5880_state_t *prev,
             const bcm5880_event_t *event,
             bcm5880_state_t       *next,
             bcm5880_effect_list_t *effects)
{
    if (prev == NULL || event == NULL || next == NULL || effects == NULL) {
        return;
    }

    *next = *prev;
    memset(effects, 0, sizeof(*effects));

    switch (event->kind) {
    case BCM5880_EV_PROBE:
        if (prev->phase != BCM5880_PHASE_IDLE) {
            emit_probe_complete(effects, false, BCM5880_ERR_DEVICE_BUSY, 0U, 0U);
            return;
        }
        next->phase = BCM5880_PHASE_PROBE;
        emit_claim_iface(effects, BCM5880_USB_INTERFACE);
        return;

    case BCM5880_EV_OPEN:
        if (prev->phase != BCM5880_PHASE_IDLE || prev->is_open) {
            emit_status_complete(effects, BCM5880_EFF_OPEN_COMPLETE,
                                 false, BCM5880_ERR_DEVICE_BUSY);
            return;
        }
        next->phase = BCM5880_PHASE_OPEN_CLAIM;
        emit_claim_iface(effects, BCM5880_USB_INTERFACE);
        return;

    case BCM5880_EV_CLOSE:
        if (!prev->is_open) {
            emit_status_complete(effects, BCM5880_EFF_CLOSE_COMPLETE,
                                 true, BCM5880_ERR_NONE);
            return;
        }
        if (prev->phase != BCM5880_PHASE_IDLE) {
            emit_status_complete(effects, BCM5880_EFF_CLOSE_COMPLETE,
                                 false, BCM5880_ERR_DEVICE_BUSY);
            return;
        }
        send_simple_cmd(next, effects, BCM5880_CMD_CLOSE, BCM5880_PHASE_CLOSE_SESSION);
        return;

    case BCM5880_EV_ENROLL_START: {
        bcm5880_cv_msg_t msg;
        if (!prev->is_open || prev->phase != BCM5880_PHASE_IDLE) {
            emit_enroll_complete(effects, false, BCM5880_ERR_DEVICE_BUSY, NULL);
            return;
        }
        next->enroll_finger_id = event->u.enroll_start.finger_id;
        next->enroll_slot_hint = event->u.enroll_start.slot_hint;
        next->enroll_stage     = 0U;

        bcm5880_cv_msg_init(&msg,
                            BCM5880_CMD_FP_ENROLL_BEGIN,
                            next->session_handle,
                            next_seq(next));
        bcm5880_cv_msg_add_u32(&msg,
                               BCM5880_PARAM_FINGER_ID,
                               (uint32_t)next->enroll_finger_id);
        next->phase = BCM5880_PHASE_ENROLL_BEGIN;
        if (!start_cv_tx(next, effects, &msg)) {
            fail_active_phase(next, effects, BCM5880_PHASE_ENROLL_BEGIN, BCM5880_ERR_PROTO);
        }
        return;
    }

    case BCM5880_EV_VERIFY_START:
        if (!prev->is_open || prev->phase != BCM5880_PHASE_IDLE) {
            emit_status_complete(effects, BCM5880_EFF_VERIFY_COMPLETE,
                                 false, BCM5880_ERR_DEVICE_BUSY);
            return;
        }
        next->verify_target = event->u.verify_start.target;
        next->phase         = BCM5880_PHASE_VERIFY_WAIT_INTR;
        emit_intr_in(effects);
        return;

    case BCM5880_EV_IDENTIFY_START:
        if (!prev->is_open || prev->phase != BCM5880_PHASE_IDLE) {
            emit_status_complete(effects, BCM5880_EFF_IDENTIFY_COMPLETE,
                                 false, BCM5880_ERR_DEVICE_BUSY);
            return;
        }
        next->gallery_count = (event->u.identify_start.count <= BCM5880_MAX_TEMPLATES)
                                  ? event->u.identify_start.count
                                  : BCM5880_MAX_TEMPLATES;
        if (next->gallery_count > 0U) {
            memcpy(next->gallery,
                   event->u.identify_start.gallery,
                   next->gallery_count * sizeof(bcm5880_template_t));
        }
        next->phase = BCM5880_PHASE_IDENTIFY_WAIT_INTR;
        emit_intr_in(effects);
        return;

    case BCM5880_EV_LIST_START:
        if (!prev->is_open || prev->phase != BCM5880_PHASE_IDLE) {
            emit_list_complete(effects, false, BCM5880_ERR_DEVICE_BUSY, NULL, 0U);
            return;
        }
        send_simple_cmd(next, effects, BCM5880_CMD_FP_LIST, BCM5880_PHASE_LIST);
        return;

    case BCM5880_EV_DELETE_START: {
        bcm5880_cv_msg_t msg;
        if (!prev->is_open || prev->phase != BCM5880_PHASE_IDLE) {
            emit_status_complete(effects, BCM5880_EFF_DELETE_COMPLETE,
                                 false, BCM5880_ERR_DEVICE_BUSY);
            return;
        }
        next->delete_target = event->u.delete_start.target;
        bcm5880_cv_msg_init(&msg,
                            BCM5880_CMD_FP_DELETE,
                            next->session_handle,
                            next_seq(next));
        bcm5880_cv_msg_add_bytes(&msg,
                                 BCM5880_PARAM_HANDLE,
                                 next->delete_target.cv_handle,
                                 BCM5880_HANDLE_LEN);
        next->phase = BCM5880_PHASE_DELETE;
        if (!start_cv_tx(next, effects, &msg)) {
            fail_active_phase(next, effects, BCM5880_PHASE_DELETE, BCM5880_ERR_PROTO);
        }
        return;
    }

    case BCM5880_EV_CLEAR_START:
        if (!prev->is_open || prev->phase != BCM5880_PHASE_IDLE) {
            emit_status_complete(effects, BCM5880_EFF_CLEAR_COMPLETE,
                                 false, BCM5880_ERR_DEVICE_BUSY);
            return;
        }
        send_simple_cmd(next, effects, BCM5880_CMD_FP_CLEAR, BCM5880_PHASE_CLEAR);
        return;

    case BCM5880_EV_CANCEL:
        if (prev->phase == BCM5880_PHASE_IDLE ||
            prev->phase == BCM5880_PHASE_CANCELING) {
            return;
        }
        if (prev->phase == BCM5880_PHASE_ENROLL_WAIT_INTR ||
            prev->phase == BCM5880_PHASE_VERIFY_WAIT_INTR ||
            prev->phase == BCM5880_PHASE_IDENTIFY_WAIT_INTR) {
            next->cancel_origin = prev->phase;
            send_simple_cmd(next, effects, BCM5880_CMD_CANCEL, BCM5880_PHASE_CANCELING);
        } else {
            fail_active_phase(next, effects, prev->phase, BCM5880_ERR_CANCELED);
        }
        return;

    case BCM5880_EV_USB_CLAIM_DONE:
        if (!event->u.usb_iface.ok) {
            fail_active_phase(next, effects, prev->phase, event->u.usb_iface.err);
            return;
        }
        if (prev->phase == BCM5880_PHASE_PROBE) {
            send_simple_cmd(next, effects, BCM5880_CMD_GET_FW_INFO, BCM5880_PHASE_PROBE);
        } else if (prev->phase == BCM5880_PHASE_OPEN_CLAIM) {
            send_simple_cmd(next, effects, BCM5880_CMD_OPEN, BCM5880_PHASE_OPEN_SESSION);
        } else {
            fail_active_phase(next, effects, prev->phase, BCM5880_ERR_PROTO);
        }
        return;

    case BCM5880_EV_USB_RELEASE_DONE:
        if (prev->phase == BCM5880_PHASE_CLOSE_RELEASE) {
            next->is_open = false;
            next->phase   = BCM5880_PHASE_IDLE;
            emit_status_complete(effects,
                                 BCM5880_EFF_CLOSE_COMPLETE,
                                 event->u.usb_iface.ok,
                                 event->u.usb_iface.ok ? BCM5880_ERR_NONE
                                                       : event->u.usb_iface.err);
        }
        return;

    case BCM5880_EV_USB_BULK_OUT_DONE: {
        bcm5880_tx_stream_t next_tx;
        bcm5880_effect_t    e;
        size_t              chunk_len = 0U;
        bool                is_done   = false;

        if (prev->io_dir != BCM5880_IO_TX) {
            fail_active_phase(next, effects, prev->phase, BCM5880_ERR_PROTO);
            return;
        }
        if (!event->u.bulk_out.ok) {
            fail_active_phase(next, effects, prev->phase, event->u.bulk_out.err);
            return;
        }

        if (bcm5880_tx_slice_next(&prev->tx, &next_tx, e.u.bulk_out.data,
                                  &chunk_len, &is_done)) {
            next->tx               = next_tx;
            e.kind                 = BCM5880_EFF_USB_BULK_OUT;
            e.u.bulk_out.ep        = BCM5880_EP_BULK_OUT;
            e.u.bulk_out.len       = chunk_len;
            e.u.bulk_out.timeout_ms = BCM5880_TIMEOUT_CMD_MS;
            push_effect(effects, &e);
        } else {
            /* Entire request (including optional ZLP) transmitted -> start Bulk IN */
            next->io_dir = BCM5880_IO_RX;
            bcm5880_rx_accum_init(&next->rx);
            emit_bulk_in(effects);
        }
        return;
    }

    case BCM5880_EV_USB_BULK_IN_DONE: {
        bcm5880_rx_accum_t  next_rx;
        bcm5880_rx_status_t st = BCM5880_RX_ERR;
        bcm5880_cv_msg_t    resp;

        if (prev->io_dir != BCM5880_IO_RX) {
            fail_active_phase(next, effects, prev->phase, BCM5880_ERR_PROTO);
            return;
        }
        if (!event->u.bulk_in.ok) {
            fail_active_phase(next, effects, prev->phase, event->u.bulk_in.err);
            return;
        }

        bcm5880_rx_accum_feed(&prev->rx,
                              event->u.bulk_in.data,
                              event->u.bulk_in.len,
                              &next_rx,
                              &st);
        next->rx = next_rx;

        if (st == BCM5880_RX_NEED_MORE) {
            emit_bulk_in(effects);
            return;
        }
        if (st == BCM5880_RX_ERR) {
            fail_active_phase(next, effects, prev->phase, BCM5880_ERR_PROTO);
            return;
        }

        next->io_dir = BCM5880_IO_NONE;
        if (!bcm5880_cv_decode_resp(next->rx.buf, next->rx.received_len, &resp)) {
            fail_active_phase(next, effects, prev->phase, BCM5880_ERR_PROTO);
            return;
        }
        handle_cv_response(next, effects, &resp);
        return;
    }

    case BCM5880_EV_USB_INTR_IN_DONE:
        if (prev->phase != BCM5880_PHASE_ENROLL_WAIT_INTR &&
            prev->phase != BCM5880_PHASE_VERIFY_WAIT_INTR &&
            prev->phase != BCM5880_PHASE_IDENTIFY_WAIT_INTR &&
            prev->phase != BCM5880_PHASE_CANCELING) {
            return;
        }
        if (!event->u.intr_in.ok) {
            if (prev->phase == BCM5880_PHASE_CANCELING) {
                /* Interrupt wait aborted due to cancellation; wait for CANCEL cmd reply if in-flight */
                return;
            }
            fail_active_phase(next, effects, prev->phase, event->u.intr_in.err);
            return;
        }
        if (prev->phase == BCM5880_PHASE_CANCELING) {
            return;
        }
        handle_intr_event(next, effects, event->u.intr_in.data, event->u.intr_in.len);
        return;

    case BCM5880_EV_TIMEOUT:
        fail_active_phase(next, effects, prev->phase, BCM5880_ERR_DEVICE_BUSY);
        return;
    }
}

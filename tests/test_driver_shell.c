/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright (C) 2026 0a5c-linux contributors
 * End-to-End Integration Tests: FpiDeviceBcm5880 Shell + Simulated USB Hardware
 */

#include "bcm5880_driver.h"
#include "bcm5880_proto.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    bool               iface_claimed;
    uint32_t           session_handle;
    bcm5880_template_t stored[BCM5880_MAX_TEMPLATES];
    size_t             stored_count;
    uint32_t           next_slot;

    /* Simulated host-device wire queues */
    bcm5880_rx_accum_t rx_from_host;
    uint8_t            resp_buf[BCM5880_MAX_MSG_SIZE];
    size_t             resp_len;
    size_t             resp_off;

    /* Queued transfers waiting for sim_pump */
    FpiUsbTransfer    *pending_bulk[16];
    size_t             pending_bulk_count;
    FpiUsbTransfer    *pending_intr;

    /* Scripted interrupt events to inject on 0x85 */
    bcm5880_intr_msg_t intr_queue[32];
    size_t             intr_head;
    size_t             intr_tail;
    int                match_override_idx;
} SimHardware;

static bool
sim_claim_iface(void *ctx, int iface)
{
    SimHardware *sim = (SimHardware *)ctx;
    assert(iface == BCM5880_USB_INTERFACE);
    sim->iface_claimed = true;
    return true;
}

static bool
sim_release_iface(void *ctx, int iface)
{
    SimHardware *sim = (SimHardware *)ctx;
    assert(iface == BCM5880_USB_INTERFACE);
    sim->iface_claimed = false;
    return true;
}

static void
sim_queue_intr(SimHardware *sim, uint8_t event_type, uint8_t retry_reason)
{
    assert(sim->intr_tail < 32U);
    sim->intr_queue[sim->intr_tail].event_type   = event_type;
    sim->intr_queue[sim->intr_tail].retry_reason = retry_reason;
    sim->intr_queue[sim->intr_tail].quality      = 95U;
    sim->intr_tail++;
}

static void
sim_process_cv_command(SimHardware *sim, const bcm5880_cv_msg_t *cmd)
{
    bcm5880_cv_msg_t resp;
    bcm5880_cv_msg_init(&resp, cmd->cmd_id, cmd->session_handle, cmd->seq_id);

    switch (cmd->cmd_id) {
    case BCM5880_CMD_GET_FW_INFO: {
        uint8_t fw[8];
        bcm5880_write_le16(&fw[0], 2U);
        bcm5880_write_le16(&fw[2], 14U);
        bcm5880_write_le32(&fw[4], 0x58800001U);
        bcm5880_cv_msg_add_bytes(&resp, BCM5880_PARAM_FW_INFO, fw, sizeof(fw));
        break;
    }
    case BCM5880_CMD_OPEN:
        sim->session_handle = 0x1001U;
        resp.session_handle = sim->session_handle;
        bcm5880_cv_msg_add_u32(&resp, BCM5880_PARAM_U32, sim->session_handle);
        break;
    case BCM5880_CMD_CLOSE:
        sim->session_handle = 0U;
        break;
    case BCM5880_CMD_FP_INIT:
    case BCM5880_CMD_FP_ENROLL_BEGIN:
    case BCM5880_CMD_FP_CAPTURE_SWIPE:
        break;
    case BCM5880_CMD_FP_ENROLL_COMMIT: {
        const bcm5880_cv_param_t *fp = bcm5880_cv_find_param(cmd, BCM5880_PARAM_FINGER_ID);
        bcm5880_template_t        t;
        uint32_t                  slot = sim->next_slot++;
        size_t                    k;

        memset(&t, 0, sizeof(t));
        t.finger_id = (fp != NULL && fp->len >= 4U)
                          ? (uint8_t)bcm5880_read_le32(fp->data)
                          : 0U;
        t.slot_id = slot;
        for (k = 0U; k < BCM5880_HANDLE_LEN; k++) {
            t.cv_handle[k] = (uint8_t)(0x10U + slot * 7U + k);
        }
        sim->stored[sim->stored_count++] = t;
        bcm5880_cv_msg_add_bytes(&resp, BCM5880_PARAM_HANDLE, t.cv_handle, BCM5880_HANDLE_LEN);
        bcm5880_cv_msg_add_u32(&resp, BCM5880_PARAM_U32, slot);
        break;
    }
    case BCM5880_CMD_FP_VERIFY: {
        const bcm5880_cv_param_t *hp = bcm5880_cv_find_param(cmd, BCM5880_PARAM_HANDLE);
        bool found = false;
        size_t i;
        if (hp != NULL && hp->len == BCM5880_HANDLE_LEN) {
            for (i = 0U; i < sim->stored_count; i++) {
                if (memcmp(sim->stored[i].cv_handle, hp->data, BCM5880_HANDLE_LEN) == 0) {
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            resp.status = BCM5880_CV_ERR_NO_MATCH;
        }
        break;
    }
    case BCM5880_CMD_FP_IDENTIFY:
        if (sim->match_override_idx >= 0 &&
            (size_t)sim->match_override_idx < sim->stored_count) {
            bcm5880_cv_msg_add_bytes(&resp,
                                     BCM5880_PARAM_HANDLE,
                                     sim->stored[sim->match_override_idx].cv_handle,
                                     BCM5880_HANDLE_LEN);
        } else {
            resp.status = BCM5880_CV_ERR_NO_MATCH;
        }
        break;
    case BCM5880_CMD_FP_LIST: {
        uint8_t packed[BCM5880_MAX_PARAM_LEN];
        size_t  rec = 36U;
        size_t  i;
        size_t  n = sim->stored_count;
        if (n * rec > sizeof(packed)) {
            n = sizeof(packed) / rec;
        }
        memset(packed, 0, sizeof(packed));
        for (i = 0U; i < n; i++) {
            packed[i * rec + 0U] = sim->stored[i].finger_id;
            packed[i * rec + 1U] = sim->stored[i].flags;
            memcpy(&packed[i * rec + 4U], sim->stored[i].cv_handle, BCM5880_HANDLE_LEN);
        }
        bcm5880_cv_msg_add_bytes(&resp, BCM5880_PARAM_GALLERY, packed, n * rec);
        break;
    }
    case BCM5880_CMD_FP_DELETE: {
        const bcm5880_cv_param_t *hp = bcm5880_cv_find_param(cmd, BCM5880_PARAM_HANDLE);
        size_t i;
        bool deleted = false;
        if (hp != NULL && hp->len == BCM5880_HANDLE_LEN) {
            for (i = 0U; i < sim->stored_count; i++) {
                if (memcmp(sim->stored[i].cv_handle, hp->data, BCM5880_HANDLE_LEN) == 0) {
                    if (i + 1U < sim->stored_count) {
                        memmove(&sim->stored[i], &sim->stored[i + 1U],
                                (sim->stored_count - i - 1U) * sizeof(bcm5880_template_t));
                    }
                    sim->stored_count--;
                    deleted = true;
                    break;
                }
            }
        }
        if (!deleted) {
            resp.status = BCM5880_CV_ERR_NOT_FOUND;
        }
        break;
    }
    case BCM5880_CMD_FP_CLEAR:
        sim->stored_count = 0U;
        break;
    case BCM5880_CMD_CANCEL:
        if (sim->pending_intr != NULL) {
            FpiUsbTransfer *it = sim->pending_intr;
            GError         *ce = g_error_new(G_IO_ERROR, G_IO_ERROR_CANCELLED, "Cancelled");
            sim->pending_intr = NULL;
            it->callback(it, it->device, it->user_data, ce);
            g_error_free(ce);
            free(it->buffer);
            free(it);
        }
        break;
    default:
        resp.status = BCM5880_CV_ERR_INVALID_ARG;
        break;
    }

    sim->resp_off = 0U;
    assert(bcm5880_cv_encode_cmd(&resp, sim->resp_buf, sizeof(sim->resp_buf), &sim->resp_len));
}

static void
sim_submit_transfer(void *ctx, FpiUsbTransfer *transfer)
{
    SimHardware *sim = (SimHardware *)ctx;

    if (transfer->is_interrupt) {
        assert(sim->pending_intr == NULL);
        sim->pending_intr = transfer;
    } else {
        assert(sim->pending_bulk_count < 16U);
        sim->pending_bulk[sim->pending_bulk_count++] = transfer;
    }
}

static void
sim_pump(SimHardware *sim)
{
    while (sim->pending_bulk_count > 0U ||
           (sim->pending_intr != NULL && sim->intr_head < sim->intr_tail)) {
        if (sim->pending_bulk_count > 0U) {
            FpiUsbTransfer *t = sim->pending_bulk[0];
            if (sim->pending_bulk_count > 1U) {
                memmove(&sim->pending_bulk[0],
                        &sim->pending_bulk[1],
                        (sim->pending_bulk_count - 1U) * sizeof(FpiUsbTransfer *));
            }
            sim->pending_bulk_count--;

            if (t->endpoint == BCM5880_EP_BULK_OUT) {
                if (t->length > 0U) {
                    bcm5880_rx_accum_t  next_rx;
                    bcm5880_rx_status_t st = BCM5880_RX_ERR;
                    bcm5880_rx_accum_feed(&sim->rx_from_host,
                                          t->buffer,
                                          t->length,
                                          &next_rx,
                                          &st);
                    sim->rx_from_host = next_rx;
                    if (st == BCM5880_RX_COMPLETE) {
                        bcm5880_cv_msg_t cmd;
                        assert(bcm5880_cv_decode_resp(sim->rx_from_host.buf,
                                                      sim->rx_from_host.received_len,
                                                      &cmd));
                        sim_process_cv_command(sim, &cmd);
                        bcm5880_rx_accum_init(&sim->rx_from_host);
                    }
                }
                t->actual_length = (gssize)t->length;
                t->callback(t, t->device, t->user_data, NULL);
            } else if (t->endpoint == BCM5880_EP_BULK_IN) {
                size_t avail = sim->resp_len - sim->resp_off;
                size_t n     = (avail > t->length) ? t->length : avail;
                if (n > 0U) {
                    memcpy(t->buffer, &sim->resp_buf[sim->resp_off], n);
                    sim->resp_off += n;
                }
                t->actual_length = (gssize)n;
                t->callback(t, t->device, t->user_data, NULL);
            }
            free(t->buffer);
            free(t);
        } else if (sim->pending_intr != NULL && sim->intr_head < sim->intr_tail) {
            FpiUsbTransfer     *t = sim->pending_intr;
            bcm5880_intr_msg_t  m = sim->intr_queue[sim->intr_head++];
            sim->pending_intr     = NULL;
            memset(t->buffer, 0, t->length);
            t->buffer[0]     = m.event_type;
            t->buffer[1]     = m.retry_reason;
            t->buffer[2]     = m.quality;
            t->actual_length = (gssize)t->length;
            t->callback(t, t->device, t->user_data, NULL);
            free(t->buffer);
            free(t);
        }
    }
}

int
main(void)
{
    SimHardware           sim;
    Bcm5880MockUsb        usb_ops;
    GUsbDevice           *usb_dev;
    FpiDeviceBcm5880     *drv;
    FpDevice             *dev;
    Bcm5880MockCallbacks *cb;
    FpPrint              *enroll_req;
    FpPrint              *enrolled_1;
    FpPrint              *enrolled_2;
    FpPrint              *missing_print;
    GPtrArray            *gallery;
    uint32_t              i;

    memset(&sim, 0, sizeof(sim));
    sim.match_override_idx = -1;
    bcm5880_rx_accum_init(&sim.rx_from_host);

    usb_ops.claim_iface     = sim_claim_iface;
    usb_ops.release_iface   = sim_release_iface;
    usb_ops.submit_transfer = sim_submit_transfer;
    usb_ops.ctx             = &sim;

    usb_dev = bcm5880_mock_usb_device_new(&usb_ops);
    drv     = fpi_device_bcm5880_mock_new(usb_dev, BCM5880_QUIRK_NONE);
    dev     = FP_DEVICE(drv);
    cb      = bcm5880_mock_callbacks_get(dev);

    assert(strcmp(dev->klass->id, "bcm5880") == 0);
    assert(dev->klass->scan_type == FP_SCAN_TYPE_SWIPE);
    assert(dev->klass->nr_enroll_stages == 5);

    /* 1. Probe */
    dev->klass->probe(dev);
    sim_pump(&sim);
    assert(cb->probe_done && cb->last_error == NULL);
    assert(strcmp(cb->probe_id, "bcm5880-fw2.14") == 0);
    assert(!sim.iface_claimed);

    /* 2. Open */
    bcm5880_mock_callbacks_reset(dev);
    dev->klass->open(dev);
    sim_pump(&sim);
    assert(cb->open_done && cb->last_error == NULL && sim.iface_claimed);

    /* 3. Enroll 2 prints (first with a retry) */
    bcm5880_mock_callbacks_reset(dev);
    enroll_req = fp_print_new(dev);
    fp_print_set_finger(enroll_req, FP_FINGER_RIGHT_INDEX);
    dev->enroll_print = enroll_req;
    sim_queue_intr(&sim, BCM5880_INTR_SWIPE_RETRY, BCM5880_RETRY_TOO_SHORT);
    for (i = 0U; i < BCM5880_ENROLL_STAGES; i++) {
        sim_queue_intr(&sim, BCM5880_INTR_SWIPE_GOOD, 0U);
    }
    dev->klass->enroll(dev);
    sim_pump(&sim);
    assert(cb->enroll_done && cb->last_error == NULL);
    assert(cb->enroll_stages == 5 && cb->retry_count == 1);
    assert(cb->last_retry == FP_DEVICE_RETRY_TOO_SHORT);
    enrolled_1 = g_object_ref_print(cb->enrolled_print);
    g_object_unref(enroll_req);
    dev->enroll_print = NULL;

    bcm5880_mock_callbacks_reset(dev);
    enroll_req = fp_print_new(dev);
    fp_print_set_finger(enroll_req, FP_FINGER_LEFT_INDEX);
    dev->enroll_print = enroll_req;
    for (i = 0U; i < BCM5880_ENROLL_STAGES; i++) {
        sim_queue_intr(&sim, BCM5880_INTR_SWIPE_GOOD, 0U);
    }
    dev->klass->enroll(dev);
    sim_pump(&sim);
    assert(cb->enroll_done && cb->last_error == NULL);
    enrolled_2 = g_object_ref_print(cb->enrolled_print);
    g_object_unref(enroll_req);
    dev->enroll_print = NULL;

    /* 4. List (>64B multi-packet response: 44 + 8 + 72 = 124 bytes) */
    bcm5880_mock_callbacks_reset(dev);
    dev->klass->list(dev);
    sim_pump(&sim);
    assert(cb->list_done && cb->last_error == NULL);
    assert(cb->listed_prints != NULL && cb->listed_prints->len == 2U);

    /* 5. Verify (Match + Mismatch) */
    bcm5880_mock_callbacks_reset(dev);
    dev->verify_print = enrolled_1;
    sim_queue_intr(&sim, BCM5880_INTR_SWIPE_GOOD, 0U);
    dev->klass->verify(dev);
    sim_pump(&sim);
    assert(cb->verify_done && cb->last_error == NULL && cb->last_match == FPI_MATCH_SUCCESS);

    bcm5880_mock_callbacks_reset(dev);
    missing_print = fp_print_new(dev);
    {
        bcm5880_template_t bogus;
        uint8_t            blob[BCM5880_TMPL_BLOB_SIZE];
        memset(&bogus, 0xff, sizeof(bogus));
        bogus.finger_id = 1U;
        bcm5880_template_encode(&bogus, blob);
        fpi_print_set_fpi_data(missing_print,
                               g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE,
                                                         blob, sizeof(blob), 1U));
    }
    dev->verify_print = missing_print;
    sim_queue_intr(&sim, BCM5880_INTR_SWIPE_GOOD, 0U);
    dev->klass->verify(dev);
    sim_pump(&sim);
    assert(cb->verify_done && cb->last_error == NULL && cb->last_match == FPI_MATCH_FAIL);
    g_object_unref(missing_print);
    dev->verify_print = NULL;

    /* 6. Identify */
    bcm5880_mock_callbacks_reset(dev);
    gallery = g_ptr_array_new_with_free_func(g_object_unref);
    g_ptr_array_add(gallery, g_object_ref_print(enrolled_1));
    g_ptr_array_add(gallery, g_object_ref_print(enrolled_2));
    dev->identify_gallery  = gallery;
    sim.match_override_idx = 1;
    sim_queue_intr(&sim, BCM5880_INTR_SWIPE_GOOD, 0U);
    dev->klass->identify(dev);
    sim_pump(&sim);
    assert(cb->identify_done && cb->last_error == NULL);
    assert(cb->last_match == FPI_MATCH_SUCCESS && cb->identified_print == enrolled_2);

    /* 7. Cancel mid-identify wait */
    bcm5880_mock_callbacks_reset(dev);
    dev->klass->identify(dev);
    assert(sim.pending_intr != NULL);
    dev->klass->cancel(dev);
    sim_pump(&sim);
    assert(cb->identify_done && cb->last_error != NULL);
    assert(g_error_matches(cb->last_error, G_IO_ERROR, G_IO_ERROR_CANCELLED));
    g_ptr_array_unref(gallery);
    dev->identify_gallery = NULL;

    /* 8. Delete + Clear Storage */
    bcm5880_mock_callbacks_reset(dev);
    dev->delete_print = enrolled_1;
    dev->klass->delete(dev);
    sim_pump(&sim);
    assert(cb->delete_done && cb->last_error == NULL);
    assert(sim.stored_count == 1U);
    dev->delete_print = NULL;

    bcm5880_mock_callbacks_reset(dev);
    dev->klass->clear_storage(dev);
    sim_pump(&sim);
    assert(cb->clear_done && cb->last_error == NULL && sim.stored_count == 0U);

    /* 9. Close */
    bcm5880_mock_callbacks_reset(dev);
    dev->klass->close(dev);
    sim_pump(&sim);
    assert(cb->close_done && cb->last_error == NULL && !sim.iface_claimed);

    g_object_unref(enrolled_1);
    g_object_unref(enrolled_2);
    bcm5880_mock_device_free(dev);
    bcm5880_mock_usb_device_free(usb_dev);

    printf("test_driver_shell: all integration tests passed\n");
    return 0;
}

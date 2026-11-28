/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Copyright (C) 2026 0a5c-linux contributors
 * Unit Tests: Pure BCM5880 State Machine (Immutability, Determinism, Flows)
 */

#include "bcm5880_proto.h"
#include "bcm5880_state.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void
step_checked(bcm5880_state_t       *cur,
             const bcm5880_event_t *ev,
             bcm5880_effect_list_t *effects)
{
    bcm5880_state_t prev_copy = *cur;
    bcm5880_state_t next_a;
    bcm5880_state_t next_b;
    bcm5880_effect_list_t eff_b;

    bcm5880_step(cur, ev, &next_a, effects);
    /* Verify prev was not mutated */
    assert(memcmp(cur, &prev_copy, sizeof(prev_copy)) == 0);

    /* Verify determinism: identical inputs produce identical outputs */
    bcm5880_step(&prev_copy, ev, &next_b, &eff_b);
    assert(memcmp(&next_a, &next_b, sizeof(next_a)) == 0);
    assert(memcmp(effects, &eff_b, sizeof(eff_b)) == 0);

    *cur = next_a;
}

static void
feed_bulk_response(bcm5880_state_t       *state,
                   const bcm5880_cv_msg_t *resp,
                   bcm5880_effect_list_t *last_effects)
{
    uint8_t raw[BCM5880_MAX_MSG_SIZE];
    size_t  len = 0U;
    size_t  off = 0U;

    assert(bcm5880_cv_encode_cmd(resp, raw, sizeof(raw), &len));
    while (off < len) {
        bcm5880_event_t ev;
        size_t chunk = (len - off > BCM5880_BULK_PKT_SIZE)
                           ? BCM5880_BULK_PKT_SIZE
                           : (len - off);
        memset(&ev, 0, sizeof(ev));
        ev.kind           = BCM5880_EV_USB_BULK_IN_DONE;
        ev.u.bulk_in.ok   = true;
        ev.u.bulk_in.len  = chunk;
        memcpy(ev.u.bulk_in.data, &raw[off], chunk);
        step_checked(state, &ev, last_effects);
        off += chunk;
    }
}

static void
drain_bulk_out(bcm5880_state_t       *state,
               bcm5880_effect_list_t *effects,
               bcm5880_cv_msg_t      *out_cmd)
{
    bcm5880_rx_accum_t acc;
    bcm5880_rx_accum_init(&acc);

    for (;;) {
        bool sent_out = false;
        size_t i;
        for (i = 0U; i < effects->count; i++) {
            if (effects->items[i].kind == BCM5880_EFF_USB_BULK_OUT) {
                bcm5880_event_t     ev;
                bcm5880_rx_accum_t  acc_next;
                bcm5880_rx_status_t st = BCM5880_RX_ERR;

                if (effects->items[i].u.bulk_out.len > 0U) {
                    bcm5880_rx_accum_feed(&acc,
                                          effects->items[i].u.bulk_out.data,
                                          effects->items[i].u.bulk_out.len,
                                          &acc_next,
                                          &st);
                    acc = acc_next;
                }

                memset(&ev, 0, sizeof(ev));
                ev.kind                 = BCM5880_EV_USB_BULK_OUT_DONE;
                ev.u.bulk_out.ok        = true;
                ev.u.bulk_out.transferred = effects->items[i].u.bulk_out.len;
                step_checked(state, &ev, effects);
                sent_out = true;
                break;
            }
        }
        if (!sent_out) {
            break;
        }
    }

    assert(bcm5880_cv_decode_resp(acc.buf, acc.received_len, out_cmd));
}

static void
send_intr(bcm5880_state_t       *state,
          uint8_t                ev_type,
          uint8_t                retry_reason,
          bcm5880_effect_list_t *effects)
{
    bcm5880_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind               = BCM5880_EV_USB_INTR_IN_DONE;
    ev.u.intr_in.ok       = true;
    ev.u.intr_in.len      = BCM5880_INTR_PKT_SIZE;
    ev.u.intr_in.data[0]  = ev_type;
    ev.u.intr_in.data[1]  = retry_reason;
    ev.u.intr_in.data[2]  = 90U;
    step_checked(state, &ev, effects);
}

static void
test_open_enroll_with_retries_and_close(void)
{
    bcm5880_state_t       s;
    bcm5880_event_t       ev;
    bcm5880_effect_list_t eff;
    bcm5880_cv_msg_t      cmd;
    bcm5880_cv_msg_t      resp;
    uint8_t               handle[BCM5880_HANDLE_LEN];
    uint32_t              stage;

    bcm5880_state_init(&s, BCM5880_QUIRK_NONE);

    /* Open */
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_OPEN;
    step_checked(&s, &ev, &eff);
    assert(eff.count == 1U && eff.items[0].kind == BCM5880_EFF_USB_CLAIM_IFACE);

    memset(&ev, 0, sizeof(ev));
    ev.kind           = BCM5880_EV_USB_CLAIM_DONE;
    ev.u.usb_iface.ok = true;
    step_checked(&s, &ev, &eff);
    drain_bulk_out(&s, &eff, &cmd);
    assert(cmd.cmd_id == BCM5880_CMD_OPEN);

    bcm5880_cv_msg_init(&resp, BCM5880_CMD_OPEN, 0x77U, cmd.seq_id);
    bcm5880_cv_msg_add_u32(&resp, BCM5880_PARAM_U32, 0x77U);
    feed_bulk_response(&s, &resp, &eff);
    drain_bulk_out(&s, &eff, &cmd);
    assert(cmd.cmd_id == BCM5880_CMD_FP_INIT);

    bcm5880_cv_msg_init(&resp, BCM5880_CMD_FP_INIT, 0x77U, cmd.seq_id);
    feed_bulk_response(&s, &resp, &eff);
    assert(s.is_open && s.phase == BCM5880_PHASE_IDLE);
    assert(eff.items[0].kind == BCM5880_EFF_OPEN_COMPLETE && eff.items[0].u.status_done.ok);

    /* Enroll Start */
    memset(&ev, 0, sizeof(ev));
    ev.kind                      = BCM5880_EV_ENROLL_START;
    ev.u.enroll_start.finger_id  = 7U;
    ev.u.enroll_start.slot_hint  = 2U;
    step_checked(&s, &ev, &eff);
    drain_bulk_out(&s, &eff, &cmd);
    assert(cmd.cmd_id == BCM5880_CMD_FP_ENROLL_BEGIN);

    bcm5880_cv_msg_init(&resp, BCM5880_CMD_FP_ENROLL_BEGIN, 0x77U, cmd.seq_id);
    feed_bulk_response(&s, &resp, &eff);
    assert(s.phase == BCM5880_PHASE_ENROLL_WAIT_INTR);

    /* Inject a TOO_FAST retry before stage 1 */
    send_intr(&s, BCM5880_INTR_SWIPE_RETRY, BCM5880_RETRY_TOO_FAST, &eff);
    assert(eff.items[0].kind == BCM5880_EFF_ENROLL_PROGRESS);
    assert(eff.items[0].u.enroll_progress.retry == BCM5880_RETRY_TOO_FAST);
    assert(eff.items[1].kind == BCM5880_EFF_USB_INTR_IN);

    /* Complete 5 swipe stages */
    for (stage = 0U; stage < BCM5880_ENROLL_STAGES; stage++) {
        send_intr(&s, BCM5880_INTR_SWIPE_GOOD, 0U, &eff);
        drain_bulk_out(&s, &eff, &cmd);
        assert(cmd.cmd_id == BCM5880_CMD_FP_CAPTURE_SWIPE);
        bcm5880_cv_msg_init(&resp, BCM5880_CMD_FP_CAPTURE_SWIPE, 0x77U, cmd.seq_id);
        feed_bulk_response(&s, &resp, &eff);
    }

    /* Should now send COMMIT */
    drain_bulk_out(&s, &eff, &cmd);
    assert(cmd.cmd_id == BCM5880_CMD_FP_ENROLL_COMMIT);

    memset(handle, 0x42U, sizeof(handle));
    bcm5880_cv_msg_init(&resp, BCM5880_CMD_FP_ENROLL_COMMIT, 0x77U, cmd.seq_id);
    bcm5880_cv_msg_add_bytes(&resp, BCM5880_PARAM_HANDLE, handle, sizeof(handle));
    bcm5880_cv_msg_add_u32(&resp, BCM5880_PARAM_U32, 2U);
    feed_bulk_response(&s, &resp, &eff);

    assert(s.phase == BCM5880_PHASE_IDLE);
    assert(eff.items[0].kind == BCM5880_EFF_ENROLL_COMPLETE);
    assert(eff.items[0].u.enroll_done.ok);
    assert(eff.items[0].u.enroll_done.tmpl.finger_id == 7U);
    assert(memcmp(eff.items[0].u.enroll_done.tmpl.cv_handle, handle, sizeof(handle)) == 0);

    /* Close */
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_CLOSE;
    step_checked(&s, &ev, &eff);
    drain_bulk_out(&s, &eff, &cmd);
    assert(cmd.cmd_id == BCM5880_CMD_CLOSE);

    bcm5880_cv_msg_init(&resp, BCM5880_CMD_CLOSE, 0x77U, cmd.seq_id);
    feed_bulk_response(&s, &resp, &eff);
    assert(eff.items[0].kind == BCM5880_EFF_USB_RELEASE_IFACE);

    memset(&ev, 0, sizeof(ev));
    ev.kind           = BCM5880_EV_USB_RELEASE_DONE;
    ev.u.usb_iface.ok = true;
    step_checked(&s, &ev, &eff);
    assert(!s.is_open && s.phase == BCM5880_PHASE_IDLE);
    assert(eff.items[0].kind == BCM5880_EFF_CLOSE_COMPLETE && eff.items[0].u.status_done.ok);
}

static void
test_cancel_during_verify_wait(void)
{
    bcm5880_state_t       s;
    bcm5880_event_t       ev;
    bcm5880_effect_list_t eff;
    bcm5880_cv_msg_t      cmd;
    bcm5880_cv_msg_t      resp;

    bcm5880_state_init(&s, BCM5880_QUIRK_NONE);
    s.is_open        = true;
    s.session_handle = 5U;

    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_VERIFY_START;
    step_checked(&s, &ev, &eff);
    assert(s.phase == BCM5880_PHASE_VERIFY_WAIT_INTR);

    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_CANCEL;
    step_checked(&s, &ev, &eff);
    assert(s.phase == BCM5880_PHASE_CANCELING);

    drain_bulk_out(&s, &eff, &cmd);
    assert(cmd.cmd_id == BCM5880_CMD_CANCEL);

    bcm5880_cv_msg_init(&resp, BCM5880_CMD_CANCEL, 5U, cmd.seq_id);
    feed_bulk_response(&s, &resp, &eff);

    assert(s.phase == BCM5880_PHASE_IDLE);
    assert(eff.items[0].kind == BCM5880_EFF_VERIFY_COMPLETE);
    assert(!eff.items[0].u.status_done.ok);
    assert(eff.items[0].u.status_done.err == BCM5880_ERR_CANCELED);
}

int
main(void)
{
    test_open_enroll_with_retries_and_close();
    test_cancel_during_verify_wait();
    printf("test_state_machine: all tests passed\n");
    return 0;
}

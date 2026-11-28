/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) libfprint FpDevice Driver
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

#include "bcm5880_driver.h"
#include "../core/bcm5880_proto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

G_DEFINE_TYPE(FpiDeviceBcm5880, fpi_device_bcm5880, FP_TYPE_DEVICE)

static const FpIdEntry bcm5880_id_table[] = {
    { .vid = BCM5880_USB_VID, .pid = BCM5880_USB_PID_5801, .driver_data = BCM5880_QUIRK_NONE },
    { .vid = BCM5880_USB_VID, .pid = BCM5880_USB_PID_5800, .driver_data = BCM5880_QUIRK_USH_BASE },
    { .vid = BCM5880_USB_VID, .pid = BCM5880_USB_PID_5802, .driver_data = BCM5880_QUIRK_CONTACTLESS },
    { .vid = 0U, .pid = 0U, .driver_data = 0UL }
};

static void
trace_hex_packet(const FpiDeviceBcm5880 *self,
                 const char             *dir,
                 guint8                  ep,
                 const guint8           *buf,
                 gsize                   len)
{
    char   line[256];
    gsize  pos = 0U;
    gsize  i;

    if (!self->trace_hex) {
        return;
    }

    for (i = 0U; i < len && pos + 4U < sizeof(line); i++) {
        int written = snprintf(&line[pos], sizeof(line) - pos, "%02x ", buf[i]);
        if (written > 0) {
            pos += (gsize)written;
        }
    }
    line[pos] = '\0';
    fp_dbg("BCM5880 %s ep=0x%02x len=%zu: %s", dir, ep, (size_t)len, line);
}

static GError *
map_err_to_gerror(bcm5880_err_t err)
{
    switch (err) {
    case BCM5880_ERR_NONE:
        return NULL;
    case BCM5880_ERR_CANCELED:
        return g_error_new(G_IO_ERROR, G_IO_ERROR_CANCELLED, "Operation cancelled");
    case BCM5880_ERR_PROTO:
        return fpi_device_error_new(FP_DEVICE_ERROR_PROTO);
    case BCM5880_ERR_DEVICE_BUSY:
        return fpi_device_error_new(FP_DEVICE_ERROR_BUSY);
    case BCM5880_ERR_NOT_SUPPORTED:
        return fpi_device_error_new(FP_DEVICE_ERROR_NOT_SUPPORTED);
    case BCM5880_ERR_DATA_INVALID:
        return fpi_device_error_new(FP_DEVICE_ERROR_DATA_INVALID);
    case BCM5880_ERR_DATA_NOT_FOUND:
        return fpi_device_error_new(FP_DEVICE_ERROR_DATA_NOT_FOUND);
    case BCM5880_ERR_DATA_FULL:
        return fpi_device_error_new(FP_DEVICE_ERROR_DATA_FULL);
    case BCM5880_ERR_USB:
    case BCM5880_ERR_GENERAL:
    default:
        return fpi_device_error_new(FP_DEVICE_ERROR_GENERAL);
    }
}

static GError *
map_retry_to_gerror(bcm5880_retry_t retry)
{
    switch (retry) {
    case BCM5880_RETRY_TOO_SHORT:
        return fpi_device_retry_new(FP_DEVICE_RETRY_TOO_SHORT);
    case BCM5880_RETRY_TOO_FAST:
        return fpi_device_retry_new(FP_DEVICE_RETRY_TOO_FAST);
    case BCM5880_RETRY_CENTER_FINGER:
    case BCM5880_RETRY_SENSOR_DIRTY:
        return fpi_device_retry_new(FP_DEVICE_RETRY_CENTER_FINGER);
    case BCM5880_RETRY_REMOVE_FINGER:
        return fpi_device_retry_new(FP_DEVICE_RETRY_REMOVE_FINGER);
    case BCM5880_RETRY_GENERAL:
    default:
        return fpi_device_retry_new(FP_DEVICE_RETRY_GENERAL);
    }
}

static bcm5880_err_t
classify_usb_error(const GError *error)
{
    if (error != NULL && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        return BCM5880_ERR_CANCELED;
    }
    return BCM5880_ERR_USB;
}

static gboolean
template_from_fp_print(FpPrint *print, bcm5880_template_t *out_tmpl)
{
    GVariant      *variant = NULL;
    gconstpointer  raw     = NULL;
    gsize          len     = 0U;

    if (print == NULL || out_tmpl == NULL) {
        return FALSE;
    }

#ifdef BCM5880_STANDALONE_SHIM
    variant = fpi_print_get_fpi_data(print);
#else
    g_object_get(print, "fpi-data", &variant, NULL);
#endif
    if (variant == NULL) {
        return FALSE;
    }

    raw = g_variant_get_fixed_array(variant, &len, 1U);
    if (raw == NULL || len != BCM5880_TMPL_BLOB_SIZE) {
        g_variant_unref(variant);
        return FALSE;
    }

    if (!bcm5880_template_decode((const uint8_t *)raw, out_tmpl)) {
        g_variant_unref(variant);
        return FALSE;
    }

    g_variant_unref(variant);
    return TRUE;
}

static FpPrint *
fp_print_from_template(FpDevice *device, const bcm5880_template_t *tmpl)
{
    FpPrint  *print = fp_print_new(device);
    uint8_t   blob[BCM5880_TMPL_BLOB_SIZE];
    GVariant *variant;

    bcm5880_template_encode(tmpl, blob);
    fpi_print_set_type(print, FPI_PRINT_RAW);
    fpi_print_set_device_stored(print, TRUE);
    fp_print_set_finger(print, (FpFinger)tmpl->finger_id);

    variant = g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE,
                                          blob,
                                          BCM5880_TMPL_BLOB_SIZE,
                                          1U);
#ifdef BCM5880_STANDALONE_SHIM
    fpi_print_set_fpi_data(print, variant);
#else
    g_object_set(print, "fpi-data", variant, NULL);
#endif
    return print;
}

static void
on_bulk_out_cb(FpiUsbTransfer *transfer,
               FpDevice       *device,
               gpointer        user_data,
               GError         *error)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    (void)user_data;
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_USB_BULK_OUT_DONE;
    if (error != NULL) {
        ev.u.bulk_out.ok  = false;
        ev.u.bulk_out.err = classify_usb_error(error);
    } else {
        ev.u.bulk_out.ok          = true;
        ev.u.bulk_out.err         = BCM5880_ERR_NONE;
        ev.u.bulk_out.transferred = (transfer->actual_length >= 0)
                                        ? (size_t)transfer->actual_length
                                        : 0U;
    }
    bcm5880_dispatch(self, &ev);
}

static void
on_bulk_in_cb(FpiUsbTransfer *transfer,
              FpDevice       *device,
              gpointer        user_data,
              GError         *error)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    (void)user_data;
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_USB_BULK_IN_DONE;
    if (error != NULL) {
        ev.u.bulk_in.ok  = false;
        ev.u.bulk_in.err = classify_usb_error(error);
    } else if (transfer->actual_length < 0 ||
               (size_t)transfer->actual_length > BCM5880_BULK_PKT_SIZE) {
        ev.u.bulk_in.ok  = false;
        ev.u.bulk_in.err = BCM5880_ERR_PROTO;
    } else {
        size_t n = (size_t)transfer->actual_length;
        ev.u.bulk_in.ok  = true;
        ev.u.bulk_in.err = BCM5880_ERR_NONE;
        ev.u.bulk_in.len = n;
        if (n > 0U) {
            memcpy(ev.u.bulk_in.data, transfer->buffer, n);
            trace_hex_packet(self, "RX-BULK", transfer->endpoint,
                             ev.u.bulk_in.data, n);
        }
    }
    bcm5880_dispatch(self, &ev);
}

static void
on_intr_in_cb(FpiUsbTransfer *transfer,
              FpDevice       *device,
              gpointer        user_data,
              GError         *error)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    (void)user_data;
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_USB_INTR_IN_DONE;
    if (error != NULL) {
        ev.u.intr_in.ok  = false;
        ev.u.intr_in.err = classify_usb_error(error);
    } else if (transfer->actual_length < 0 ||
               (size_t)transfer->actual_length > BCM5880_INTR_PKT_SIZE) {
        ev.u.intr_in.ok  = false;
        ev.u.intr_in.err = BCM5880_ERR_PROTO;
    } else {
        size_t n = (size_t)transfer->actual_length;
        ev.u.intr_in.ok  = true;
        ev.u.intr_in.err = BCM5880_ERR_NONE;
        ev.u.intr_in.len = n;
        if (n > 0U) {
            memcpy(ev.u.intr_in.data, transfer->buffer, n);
            trace_hex_packet(self, "RX-INTR", transfer->endpoint,
                             ev.u.intr_in.data, n);
        }
    }
    bcm5880_dispatch(self, &ev);
}

void
bcm5880_run_effects(FpiDeviceBcm5880            *self,
                    const bcm5880_effect_list_t *effects)
{
    FpDevice *dev = FP_DEVICE(self);
    size_t    i;

    for (i = 0U; i < effects->count; i++) {
        const bcm5880_effect_t *eff = &effects->items[i];

        switch (eff->kind) {
        case BCM5880_EFF_USB_CLAIM_IFACE: {
            GError         *err = NULL;
            bcm5880_event_t ev;
            gboolean        ok;

            ok = g_usb_device_claim_interface(
                fpi_device_get_usb_device(dev),
                eff->u.usb_iface.iface,
                G_USB_DEVICE_CLAIM_INTERFACE_BIND_KERNEL_DRIVER,
                &err);
            memset(&ev, 0, sizeof(ev));
            ev.kind           = BCM5880_EV_USB_CLAIM_DONE;
            ev.u.usb_iface.ok = (ok != FALSE);
            ev.u.usb_iface.err = ok ? BCM5880_ERR_NONE : BCM5880_ERR_USB;
            g_clear_error(&err);
            bcm5880_dispatch(self, &ev);
            break;
        }

        case BCM5880_EFF_USB_RELEASE_IFACE: {
            GError         *err = NULL;
            bcm5880_event_t ev;
            gboolean        ok;

            ok = g_usb_device_release_interface(
                fpi_device_get_usb_device(dev),
                eff->u.usb_iface.iface,
                G_USB_DEVICE_CLAIM_INTERFACE_BIND_KERNEL_DRIVER,
                &err);
            memset(&ev, 0, sizeof(ev));
            ev.kind            = BCM5880_EV_USB_RELEASE_DONE;
            ev.u.usb_iface.ok  = (ok != FALSE);
            ev.u.usb_iface.err = ok ? BCM5880_ERR_NONE : BCM5880_ERR_USB;
            g_clear_error(&err);
            bcm5880_dispatch(self, &ev);
            break;
        }

        case BCM5880_EFF_USB_BULK_OUT: {
            FpiUsbTransfer *tx = fpi_usb_transfer_new(dev);
            fpi_usb_transfer_fill_bulk(tx, eff->u.bulk_out.ep, eff->u.bulk_out.len);
            if (eff->u.bulk_out.len > 0U) {
                memcpy(tx->buffer, eff->u.bulk_out.data, eff->u.bulk_out.len);
            }
            trace_hex_packet(self, "TX-BULK", eff->u.bulk_out.ep,
                             eff->u.bulk_out.data, eff->u.bulk_out.len);
            fpi_usb_transfer_submit(tx, eff->u.bulk_out.timeout_ms,
                                    NULL, on_bulk_out_cb, NULL);
            break;
        }

        case BCM5880_EFF_USB_BULK_IN: {
            FpiUsbTransfer *rx = fpi_usb_transfer_new(dev);
            fpi_usb_transfer_fill_bulk(rx, eff->u.bulk_in.ep, eff->u.bulk_in.max_len);
            fpi_usb_transfer_submit(rx, eff->u.bulk_in.timeout_ms,
                                    NULL, on_bulk_in_cb, NULL);
            break;
        }

        case BCM5880_EFF_USB_INTR_IN: {
            FpiUsbTransfer *intr = fpi_usb_transfer_new(dev);
            fpi_usb_transfer_fill_interrupt(intr, eff->u.intr_in.ep, eff->u.intr_in.max_len);
            fpi_usb_transfer_submit(intr, eff->u.intr_in.timeout_ms,
                                    fpi_device_get_cancellable(dev),
                                    on_intr_in_cb, NULL);
            break;
        }

        case BCM5880_EFF_SET_DEVICE_META:
            self->fw_major = eff->u.meta.fw_major;
            self->fw_minor = eff->u.meta.fw_minor;
            self->hw_rev   = eff->u.meta.hw_rev;
            break;

        case BCM5880_EFF_PROBE_COMPLETE: {
            if (eff->u.probe_done.ok) {
                char dev_id[64];
                char dev_name[96];
                snprintf(dev_id, sizeof(dev_id), "bcm5880-fw%u.%u",
                         eff->u.probe_done.fw_major, eff->u.probe_done.fw_minor);
                snprintf(dev_name, sizeof(dev_name),
                         "Broadcom BCM5880 ControlVault (FW %u.%u)",
                         eff->u.probe_done.fw_major, eff->u.probe_done.fw_minor);
                fpi_device_probe_complete(dev, dev_id, dev_name, NULL);
            } else {
                fpi_device_probe_complete(dev, NULL, NULL,
                                          map_err_to_gerror(eff->u.probe_done.err));
            }
            break;
        }

        case BCM5880_EFF_OPEN_COMPLETE:
            fpi_device_open_complete(dev,
                                     eff->u.status_done.ok
                                         ? NULL
                                         : map_err_to_gerror(eff->u.status_done.err));
            break;

        case BCM5880_EFF_CLOSE_COMPLETE:
            fpi_device_close_complete(dev,
                                      eff->u.status_done.ok
                                          ? NULL
                                          : map_err_to_gerror(eff->u.status_done.err));
            break;

        case BCM5880_EFF_ENROLL_PROGRESS: {
            GError *retry_err = NULL;
            if (eff->u.enroll_progress.retry != BCM5880_RETRY_NONE) {
                retry_err = map_retry_to_gerror(eff->u.enroll_progress.retry);
            }
            fpi_device_enroll_progress(dev,
                                       (gint)eff->u.enroll_progress.stage,
                                       NULL,
                                       retry_err);
            break;
        }

        case BCM5880_EFF_ENROLL_COMPLETE:
            if (eff->u.enroll_done.ok) {
                FpPrint *print = NULL;
                fpi_device_get_enroll_data(dev, &print);
                if (print != NULL) {
                    uint8_t   blob[BCM5880_TMPL_BLOB_SIZE];
                    GVariant *variant;

                    bcm5880_template_encode(&eff->u.enroll_done.tmpl, blob);
                    fpi_print_set_type(print, FPI_PRINT_RAW);
                    fpi_print_set_device_stored(print, TRUE);
                    variant = g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE,
                                                          blob,
                                                          BCM5880_TMPL_BLOB_SIZE,
                                                          1U);
#ifdef BCM5880_STANDALONE_SHIM
                    fpi_print_set_fpi_data(print, variant);
#else
                    g_object_set(print, "fpi-data", variant, NULL);
#endif
                }
                fpi_device_enroll_complete(dev,
                                           print ? g_object_ref_print(print) : NULL,
                                           NULL);
            } else {
                fpi_device_enroll_complete(dev, NULL,
                                           map_err_to_gerror(eff->u.enroll_done.err));
            }
            break;

        case BCM5880_EFF_VERIFY_REPORT: {
            FpPrint *print = NULL;
            fpi_device_get_verify_data(dev, &print);
            if (eff->u.match_report.retry != BCM5880_RETRY_NONE) {
                fpi_device_verify_report(dev, FPI_MATCH_ERROR, NULL,
                                         map_retry_to_gerror(eff->u.match_report.retry));
            } else if (eff->u.match_report.matched) {
                fpi_device_verify_report(dev, FPI_MATCH_SUCCESS, print, NULL);
            } else {
                fpi_device_verify_report(dev, FPI_MATCH_FAIL, print, NULL);
            }
            break;
        }

        case BCM5880_EFF_VERIFY_COMPLETE:
            fpi_device_verify_complete(dev,
                                       eff->u.status_done.ok
                                           ? NULL
                                           : map_err_to_gerror(eff->u.status_done.err));
            break;

        case BCM5880_EFF_IDENTIFY_REPORT: {
            GPtrArray *prints = NULL;
            FpPrint   *match  = NULL;
            fpi_device_get_identify_data(dev, &prints);
            if (eff->u.match_report.retry != BCM5880_RETRY_NONE) {
                fpi_device_identify_report(dev, NULL, NULL,
                                           map_retry_to_gerror(eff->u.match_report.retry));
            } else if (eff->u.match_report.matched &&
                       prints != NULL &&
                       eff->u.match_report.matched_idx < (size_t)prints->len) {
                match = (FpPrint *)g_ptr_array_index(prints,
                                                     (guint)eff->u.match_report.matched_idx);
                fpi_device_identify_report(dev, match, match, NULL);
            } else {
                fpi_device_identify_report(dev, NULL, NULL, NULL);
            }
            break;
        }

        case BCM5880_EFF_IDENTIFY_COMPLETE:
            fpi_device_identify_complete(dev,
                                         eff->u.status_done.ok
                                             ? NULL
                                             : map_err_to_gerror(eff->u.status_done.err));
            break;

        case BCM5880_EFF_LIST_COMPLETE:
            if (eff->u.list_done.ok) {
                GPtrArray *arr = g_ptr_array_new_with_free_func(g_object_unref);
                size_t     j;
                for (j = 0U; j < eff->u.list_done.count; j++) {
                    FpPrint *p = fp_print_from_template(dev,
                                                        &eff->u.list_done.templates[j]);
                    g_ptr_array_add(arr, p);
                }
                fpi_device_list_complete(dev, arr, NULL);
            } else {
                fpi_device_list_complete(dev, NULL,
                                         map_err_to_gerror(eff->u.list_done.err));
            }
            break;

        case BCM5880_EFF_DELETE_COMPLETE:
            fpi_device_delete_complete(dev,
                                       eff->u.status_done.ok
                                           ? NULL
                                           : map_err_to_gerror(eff->u.status_done.err));
            break;

        case BCM5880_EFF_CLEAR_COMPLETE:
            fpi_device_clear_storage_complete(dev,
                                              eff->u.status_done.ok
                                                  ? NULL
                                                  : map_err_to_gerror(eff->u.status_done.err));
            break;
        }
    }
}

void
bcm5880_dispatch(FpiDeviceBcm5880 *self, const bcm5880_event_t *ev)
{
    bcm5880_state_t       next_state;
    bcm5880_effect_list_t effects;

    bcm5880_step(&self->state, ev, &next_state, &effects);
    self->state = next_state;
    bcm5880_run_effects(self, &effects);
}

static void
dev_probe(FpDevice *device)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    bcm5880_state_init(&self->state, (uint32_t)fpi_device_get_driver_data(device));
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_PROBE;
    bcm5880_dispatch(self, &ev);
}

static void
dev_open(FpDevice *device)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    bcm5880_state_init(&self->state, (uint32_t)fpi_device_get_driver_data(device));
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_OPEN;
    bcm5880_dispatch(self, &ev);
}

static void
dev_close(FpDevice *device)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_CLOSE;
    bcm5880_dispatch(self, &ev);
}

static void
dev_enroll(FpDevice *device)
{
    FpiDeviceBcm5880 *self  = FPI_DEVICE_BCM5880(device);
    FpPrint          *print = NULL;
    bcm5880_event_t   ev;

    fpi_device_get_enroll_data(device, &print);
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_ENROLL_START;
    ev.u.enroll_start.finger_id = (print != NULL)
                                      ? (uint8_t)fp_print_get_finger(print)
                                      : (uint8_t)FP_FINGER_UNKNOWN;
    ev.u.enroll_start.slot_hint = 0U;
    bcm5880_dispatch(self, &ev);
}

static void
dev_verify(FpDevice *device)
{
    FpiDeviceBcm5880 *self  = FPI_DEVICE_BCM5880(device);
    FpPrint          *print = NULL;
    bcm5880_event_t   ev;

    fpi_device_get_verify_data(device, &print);
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_VERIFY_START;
    if (!template_from_fp_print(print, &ev.u.verify_start.target)) {
        fpi_device_verify_complete(device,
                                   fpi_device_error_new(FP_DEVICE_ERROR_DATA_INVALID));
        return;
    }
    bcm5880_dispatch(self, &ev);
}

static void
dev_identify(FpDevice *device)
{
    FpiDeviceBcm5880 *self   = FPI_DEVICE_BCM5880(device);
    GPtrArray        *prints = NULL;
    bcm5880_event_t   ev;
    guint             i;

    fpi_device_get_identify_data(device, &prints);
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_IDENTIFY_START;
    if (prints != NULL) {
        for (i = 0U; i < prints->len && ev.u.identify_start.count < BCM5880_MAX_TEMPLATES; i++) {
            FpPrint *p = (FpPrint *)g_ptr_array_index(prints, i);
            bcm5880_template_t tmpl;
            if (template_from_fp_print(p, &tmpl)) {
                ev.u.identify_start.gallery[ev.u.identify_start.count] = tmpl;
                ev.u.identify_start.count++;
            }
        }
    }
    bcm5880_dispatch(self, &ev);
}

static void
dev_list(FpDevice *device)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_LIST_START;
    bcm5880_dispatch(self, &ev);
}

static void
dev_delete(FpDevice *device)
{
    FpiDeviceBcm5880 *self  = FPI_DEVICE_BCM5880(device);
    FpPrint          *print = NULL;
    bcm5880_event_t   ev;

    fpi_device_get_delete_data(device, &print);
    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_DELETE_START;
    if (!template_from_fp_print(print, &ev.u.delete_start.target)) {
        fpi_device_delete_complete(device,
                                   fpi_device_error_new(FP_DEVICE_ERROR_DATA_INVALID));
        return;
    }
    bcm5880_dispatch(self, &ev);
}

static void
dev_clear_storage(FpDevice *device)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_CLEAR_START;
    bcm5880_dispatch(self, &ev);
}

static void
dev_cancel(FpDevice *device)
{
    FpiDeviceBcm5880 *self = FPI_DEVICE_BCM5880(device);
    bcm5880_event_t   ev;

    memset(&ev, 0, sizeof(ev));
    ev.kind = BCM5880_EV_CANCEL;
    bcm5880_dispatch(self, &ev);
}

static void
fpi_device_bcm5880_init(FpiDeviceBcm5880 *self)
{
    const char *env_trace = getenv("FP_BCM5880_TRACE_HEX");

    bcm5880_state_init(&self->state, BCM5880_QUIRK_NONE);
    self->trace_hex = (env_trace != NULL && env_trace[0] == '1') ? TRUE : FALSE;
}

static void
fpi_device_bcm5880_class_init(FpiDeviceBcm5880Class *klass)
{
    FpDeviceClass *dev_class = FP_DEVICE_CLASS(klass);

    dev_class->id               = "bcm5880";
    dev_class->full_name        = "Broadcom BCM5880 ControlVault Fingerprint Sensor";
    dev_class->type             = FP_DEVICE_TYPE_USB;
    dev_class->id_table         = bcm5880_id_table;
    dev_class->scan_type        = FP_SCAN_TYPE_SWIPE;
    dev_class->nr_enroll_stages = (gint)BCM5880_ENROLL_STAGES;
    dev_class->features         = FP_DEVICE_FEATURE_VERIFY |
                                  FP_DEVICE_FEATURE_IDENTIFY |
                                  FP_DEVICE_FEATURE_STORAGE |
                                  FP_DEVICE_FEATURE_STORAGE_LIST |
                                  FP_DEVICE_FEATURE_STORAGE_DELETE |
                                  FP_DEVICE_FEATURE_STORAGE_CLEAR;

    dev_class->probe         = dev_probe;
    dev_class->open          = dev_open;
    dev_class->close         = dev_close;
    dev_class->enroll        = dev_enroll;
    dev_class->verify        = dev_verify;
    dev_class->identify      = dev_identify;
    dev_class->list          = dev_list;
    dev_class->delete        = dev_delete;
    dev_class->clear_storage = dev_clear_storage;
    dev_class->cancel        = dev_cancel;
}

/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) Standalone Mock libfprint Runtime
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

#include "fpi_bcm5880_shim.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BCM5880_STANDALONE_SHIM

struct _GUsbDevice {
    Bcm5880MockUsb *sim;
};

void
fp_dbg(const char *fmt, ...)
{
    (void)fmt;
}

void
fp_warn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

void
fp_err(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

GError *
g_error_new(uint32_t domain, int code, const char *fmt, ...)
{
    GError *e = (GError *)calloc(1U, sizeof(GError));
    char    buf[256];
    va_list ap;

    e->domain = domain;
    e->code   = code;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    e->message = (char *)malloc(strlen(buf) + 1U);
    memcpy(e->message, buf, strlen(buf) + 1U);
    return e;
}

void
g_error_free(GError *err)
{
    if (err != NULL) {
        free(err->message);
        free(err);
    }
}

void
g_clear_error(GError **err)
{
    if (err != NULL && *err != NULL) {
        g_error_free(*err);
        *err = NULL;
    }
}

gboolean
g_error_matches(const GError *err, uint32_t domain, int code)
{
    return (err != NULL && err->domain == domain && err->code == code) ? TRUE : FALSE;
}

GPtrArray *
g_ptr_array_new_with_free_func(GDestroyNotify free_func)
{
    GPtrArray *arr = (GPtrArray *)calloc(1U, sizeof(GPtrArray));
    arr->element_free_func = free_func;
    return arr;
}

void
g_ptr_array_add(GPtrArray *arr, gpointer data)
{
    if (arr->len >= arr->cap) {
        guint new_cap = (arr->cap == 0U) ? 8U : (arr->cap * 2U);
        arr->pdata    = (gpointer *)realloc(arr->pdata, (size_t)new_cap * sizeof(gpointer));
        arr->cap      = new_cap;
    }
    arr->pdata[arr->len] = data;
    arr->len++;
}

void
g_ptr_array_unref(GPtrArray *arr)
{
    guint i;
    if (arr == NULL) {
        return;
    }
    if (arr->element_free_func != NULL) {
        for (i = 0U; i < arr->len; i++) {
            arr->element_free_func(arr->pdata[i]);
        }
    }
    free(arr->pdata);
    free(arr);
}

GVariant *
g_variant_new_fixed_array(const char   *type_str,
                          gconstpointer elements,
                          gsize         n_elements,
                          gsize         element_size)
{
    GVariant *v = (GVariant *)calloc(1U, sizeof(GVariant));
    size_t    total = n_elements * element_size;

    (void)type_str;
    v->ref_count = 1U;
    v->len       = total;
    if (total > 0U) {
        v->data = (uint8_t *)malloc(total);
        memcpy(v->data, elements, total);
    }
    return v;
}

gconstpointer
g_variant_get_fixed_array(GVariant *variant, gsize *n_elements, gsize element_size)
{
    if (variant == NULL || element_size == 0U) {
        if (n_elements != NULL) {
            *n_elements = 0U;
        }
        return NULL;
    }
    if (n_elements != NULL) {
        *n_elements = variant->len / element_size;
    }
    return variant->data;
}

void
g_variant_unref(GVariant *v)
{
    if (v == NULL) {
        return;
    }
    if (v->ref_count > 1U) {
        v->ref_count--;
        return;
    }
    free(v->data);
    free(v);
}

FpPrint *
fp_print_new(FpDevice *device)
{
    FpPrint *p = (FpPrint *)calloc(1U, sizeof(FpPrint));
    (void)device;
    p->ref_count = 1U;
    return p;
}

FpPrint *
g_object_ref_print(FpPrint *p)
{
    if (p != NULL) {
        p->ref_count++;
    }
    return p;
}

void
g_object_unref(gpointer obj)
{
    FpPrint *p = (FpPrint *)obj;
    if (p == NULL) {
        return;
    }
    if (p->ref_count > 1U) {
        p->ref_count--;
        return;
    }
    if (p->fpi_data != NULL) {
        g_variant_unref(p->fpi_data);
    }
    free(p->driver);
    free(p->device_id);
    free(p);
}

void
fpi_print_set_type(FpPrint *print, FpiPrintType type)
{
    if (print != NULL) {
        print->type = type;
    }
}

void
fpi_print_set_device_stored(FpPrint *print, gboolean device_stored)
{
    if (print != NULL) {
        print->device_stored = device_stored;
    }
}

void
fpi_print_set_fpi_data(FpPrint *print, GVariant *data)
{
    if (print == NULL) {
        return;
    }
    if (print->fpi_data != NULL) {
        g_variant_unref(print->fpi_data);
    }
    print->fpi_data = data;
}

GVariant *
fpi_print_get_fpi_data(FpPrint *print)
{
    if (print == NULL || print->fpi_data == NULL) {
        return NULL;
    }
    print->fpi_data->ref_count++;
    return print->fpi_data;
}

FpFinger
fp_print_get_finger(FpPrint *print)
{
    return (print != NULL) ? print->finger : FP_FINGER_UNKNOWN;
}

void
fp_print_set_finger(FpPrint *print, FpFinger finger)
{
    if (print != NULL) {
        print->finger = finger;
    }
}

char *
fpi_print_generate_user_id(FpPrint *print)
{
    char *s = (char *)malloc(32U);
    (void)print;
    snprintf(s, 32U, "bcm5880-mock-uid");
    return s;
}

static Bcm5880MockCallbacks *
ensure_callbacks(FpDevice *device)
{
    if (device->priv == NULL) {
        device->priv = calloc(1U, sizeof(Bcm5880MockCallbacks));
    }
    return (Bcm5880MockCallbacks *)device->priv;
}

Bcm5880MockCallbacks *
bcm5880_mock_callbacks_get(FpDevice *device)
{
    return ensure_callbacks(device);
}

void
bcm5880_mock_callbacks_reset(FpDevice *device)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    g_clear_error(&cb->last_error);
    if (cb->enrolled_print != NULL) {
        g_object_unref(cb->enrolled_print);
        cb->enrolled_print = NULL;
    }
    if (cb->listed_prints != NULL) {
        g_ptr_array_unref(cb->listed_prints);
        cb->listed_prints = NULL;
    }
    free(cb->probe_id);
    free(cb->probe_name);
    memset(cb, 0, sizeof(*cb));
}

GUsbDevice *
fpi_device_get_usb_device(FpDevice *device)
{
    return device->usb_dev;
}

unsigned long
fpi_device_get_driver_data(FpDevice *device)
{
    return device->driver_data;
}

GCancellable *
fpi_device_get_cancellable(FpDevice *device)
{
    return &device->cancellable;
}

GError *
fpi_device_retry_new(FpDeviceRetry retry)
{
    return g_error_new(FP_DEVICE_RETRY, (int)retry, "Device retry %d", (int)retry);
}

GError *
fpi_device_error_new(FpDeviceError err)
{
    return g_error_new(FP_DEVICE_ERROR, (int)err, "Device error %d", (int)err);
}

GError *
fpi_device_error_new_msg(FpDeviceError err, const char *fmt, ...)
{
    GError *e = (GError *)calloc(1U, sizeof(GError));
    char    buf[256];
    va_list ap;
    e->domain = FP_DEVICE_ERROR;
    e->code   = (int)err;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    e->message = (char *)malloc(strlen(buf) + 1U);
    memcpy(e->message, buf, strlen(buf) + 1U);
    return e;
}

static char *
mock_dup_str(const char *s)
{
    size_t len;
    char  *out;
    if (s == NULL) {
        return NULL;
    }
    len = strlen(s) + 1U;
    out = (char *)malloc(len);
    if (out != NULL) {
        memcpy(out, s, len);
    }
    return out;
}

void
fpi_device_probe_complete(FpDevice   *device,
                          const char *device_id,
                          const char *device_name,
                          GError     *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->probe_done = true;
    free(cb->probe_id);
    free(cb->probe_name);
    cb->probe_id   = mock_dup_str(device_id);
    cb->probe_name = mock_dup_str(device_name);
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_open_complete(FpDevice *device, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->open_done = true;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_close_complete(FpDevice *device, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->close_done = true;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_get_enroll_data(FpDevice *device, FpPrint **print)
{
    if (print != NULL) {
        *print = device->enroll_print;
    }
}

void
fpi_device_enroll_progress(FpDevice *device,
                           gint      completed_stages,
                           FpPrint  *print,
                           GError   *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    (void)print;
    cb->enroll_stages = completed_stages;
    if (error != NULL) {
        cb->retry_count++;
        cb->last_retry = (FpDeviceRetry)error->code;
        g_error_free(error);
    }
}

void
fpi_device_enroll_complete(FpDevice *device, FpPrint *print, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->enroll_done = true;
    if (cb->enrolled_print != NULL) {
        g_object_unref(cb->enrolled_print);
    }
    cb->enrolled_print = print;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_get_verify_data(FpDevice *device, FpPrint **print)
{
    if (print != NULL) {
        *print = device->verify_print;
    }
}

void
fpi_device_verify_report(FpDevice       *device,
                         FpiMatchResult  result,
                         FpPrint        *print,
                         GError         *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    (void)print;
    cb->last_match = result;
    if (error != NULL) {
        if (error->domain == FP_DEVICE_RETRY) {
            cb->retry_count++;
            cb->last_retry = (FpDeviceRetry)error->code;
        }
        g_error_free(error);
    }
}

void
fpi_device_verify_complete(FpDevice *device, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->verify_done = true;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_get_identify_data(FpDevice *device, GPtrArray **prints)
{
    if (prints != NULL) {
        *prints = device->identify_gallery;
    }
}

void
fpi_device_identify_report(FpDevice *device,
                           FpPrint  *match,
                           FpPrint  *print,
                           GError   *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    (void)print;
    if (error != NULL) {
        cb->last_match = FPI_MATCH_ERROR;
        if (error->domain == FP_DEVICE_RETRY) {
            cb->retry_count++;
            cb->last_retry = (FpDeviceRetry)error->code;
        }
        g_error_free(error);
    } else if (match != NULL) {
        cb->last_match       = FPI_MATCH_SUCCESS;
        cb->identified_print = match;
    } else {
        cb->last_match       = FPI_MATCH_FAIL;
        cb->identified_print = NULL;
    }
}

void
fpi_device_identify_complete(FpDevice *device, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->identify_done = true;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_list_complete(FpDevice *device, GPtrArray *prints, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->list_done = true;
    if (cb->listed_prints != NULL) {
        g_ptr_array_unref(cb->listed_prints);
    }
    cb->listed_prints = prints;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_get_delete_data(FpDevice *device, FpPrint **print)
{
    if (print != NULL) {
        *print = device->delete_print;
    }
}

void
fpi_device_delete_complete(FpDevice *device, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->delete_done = true;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

void
fpi_device_clear_storage_complete(FpDevice *device, GError *error)
{
    Bcm5880MockCallbacks *cb = ensure_callbacks(device);
    cb->clear_done = true;
    g_clear_error(&cb->last_error);
    cb->last_error = error;
}

gboolean
g_usb_device_claim_interface(GUsbDevice *self,
                             gint        interface,
                             guint       flags,
                             GError    **error)
{
    (void)flags;
    if (self != NULL && self->sim != NULL) {
        Bcm5880MockUsb *ops = self->sim;
        if (ops->claim_iface != NULL && !ops->claim_iface(ops->ctx, interface)) {
            if (error != NULL) {
                *error = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "claim failed");
            }
            return FALSE;
        }
    }
    return TRUE;
}

gboolean
g_usb_device_release_interface(GUsbDevice *self,
                               gint        interface,
                               guint       flags,
                               GError    **error)
{
    (void)flags;
    if (self != NULL && self->sim != NULL) {
        Bcm5880MockUsb *ops = self->sim;
        if (ops->release_iface != NULL && !ops->release_iface(ops->ctx, interface)) {
            if (error != NULL) {
                *error = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "release failed");
            }
            return FALSE;
        }
    }
    return TRUE;
}

FpiUsbTransfer *
fpi_usb_transfer_new(FpDevice *device)
{
    FpiUsbTransfer *t = (FpiUsbTransfer *)calloc(1U, sizeof(FpiUsbTransfer));
    t->device = device;
    return t;
}

void
fpi_usb_transfer_fill_bulk(FpiUsbTransfer *transfer, guint8 endpoint, gsize length)
{
    transfer->endpoint     = endpoint;
    transfer->is_interrupt = FALSE;
    transfer->length       = length;
    free(transfer->buffer);
    transfer->buffer    = (length > 0U) ? (guint8 *)calloc(1U, length) : NULL;
    transfer->free_func = free;
}

void
fpi_usb_transfer_fill_interrupt(FpiUsbTransfer *transfer, guint8 endpoint, gsize length)
{
    transfer->endpoint     = endpoint;
    transfer->is_interrupt = TRUE;
    transfer->length       = length;
    free(transfer->buffer);
    transfer->buffer    = (length > 0U) ? (guint8 *)calloc(1U, length) : NULL;
    transfer->free_func = free;
}

void
fpi_usb_transfer_submit(FpiUsbTransfer        *transfer,
                        guint                  timeout_ms,
                        GCancellable          *cancellable,
                        FpiUsbTransferCallback callback,
                        gpointer               user_data)
{
    transfer->timeout_ms  = timeout_ms;
    transfer->cancellable = cancellable;
    transfer->callback    = callback;
    transfer->user_data   = user_data;

    if (transfer->device != NULL &&
        transfer->device->usb_dev != NULL &&
        transfer->device->usb_dev->sim != NULL) {
        Bcm5880MockUsb *ops = transfer->device->usb_dev->sim;
        if (ops->submit_transfer != NULL) {
            ops->submit_transfer(ops->ctx, transfer);
            return;
        }
    }

    if (callback != NULL) {
        GError *err = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "No mock USB simulator");
        callback(transfer, transfer->device, user_data, err);
        g_error_free(err);
    }
    free(transfer->buffer);
    free(transfer);
}

void
bcm5880_mock_usb_attach_sim(GUsbDevice *usb_dev, Bcm5880MockUsb *sim)
{
    if (usb_dev != NULL) {
        usb_dev->sim = sim;
    }
}

GUsbDevice *
bcm5880_mock_usb_device_new(Bcm5880MockUsb *sim)
{
    GUsbDevice *d = (GUsbDevice *)calloc(1U, sizeof(GUsbDevice));
    d->sim = sim;
    return d;
}

void
bcm5880_mock_usb_device_free(GUsbDevice *usb_dev)
{
    free(usb_dev);
}

void
bcm5880_mock_device_free(FpDevice *device)
{
    if (device == NULL) {
        return;
    }
    if (device->priv != NULL) {
        bcm5880_mock_callbacks_reset(device);
        free(device->priv);
    }
    free(device->klass);
    free(device);
}

#endif /* BCM5880_STANDALONE_SHIM */

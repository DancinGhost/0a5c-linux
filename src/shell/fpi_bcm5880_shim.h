/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) libfprint / Standalone Build Shim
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

#ifndef FPI_BCM5880_SHIM_H
#define FPI_BCM5880_SHIM_H

#if defined(HAVE_LIBFPRINT_INTERNAL)

#include "drivers_api.h"
#define g_object_ref_print(p) g_object_ref(p)

#elif defined(HAVE_LIBFPRINT_TOD)

#if __has_include(<libfprint-2/tod-1/drivers_api.h>)
#include <libfprint-2/tod-1/drivers_api.h>
#else
#include <drivers_api.h>
#endif
#define g_object_ref_print(p) g_object_ref(p)

#else /* BCM5880_STANDALONE_SHIM */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef G_LOG_DOMAIN
#define G_LOG_DOMAIN "libfprint-bcm5880"
#endif

typedef int                gboolean;
typedef char               gchar;
typedef unsigned char      guchar;
typedef int                gint;
typedef unsigned int       guint;
typedef uint8_t            guint8;
typedef uint16_t           guint16;
typedef uint32_t           guint32;
typedef int32_t            gint32;
typedef size_t             gsize;
typedef ptrdiff_t          gssize;
typedef void              *gpointer;
typedef const void        *gconstpointer;
typedef unsigned long      GType;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define G_N_ELEMENTS(arr) (sizeof(arr) / sizeof((arr)[0]))
#define G_GNUC_UNUSED     __attribute__((unused))

typedef void (*GDestroyNotify)(gpointer data);

typedef struct {
    uint32_t domain;
    int      code;
    char    *message;
} GError;

typedef struct {
    int dummy;
} GCancellable;

typedef struct {
    gpointer *pdata;
    guint     len;
    guint     cap;
    GDestroyNotify element_free_func;
} GPtrArray;

typedef struct {
    uint8_t *data;
    size_t   len;
    uint32_t ref_count;
} GVariant;

typedef struct _GUsbDevice GUsbDevice;

#define G_USB_DEVICE_CLAIM_INTERFACE_BIND_KERNEL_DRIVER (1U << 0)

typedef enum {
    FP_DEVICE_TYPE_VIRTUAL = 0,
    FP_DEVICE_TYPE_UDEV,
    FP_DEVICE_TYPE_USB,
    FP_DEVICE_TYPE_SPI
} FpDeviceType;

typedef enum {
    FP_SCAN_TYPE_SWIPE = 0,
    FP_SCAN_TYPE_PRESS
} FpScanType;

typedef enum {
    FP_DEVICE_FEATURE_NONE            = 0,
    FP_DEVICE_FEATURE_CAPTURE         = 1 << 0,
    FP_DEVICE_FEATURE_IDENTIFY        = 1 << 1,
    FP_DEVICE_FEATURE_VERIFY          = 1 << 2,
    FP_DEVICE_FEATURE_STORAGE         = 1 << 3,
    FP_DEVICE_FEATURE_STORAGE_LIST    = 1 << 4,
    FP_DEVICE_FEATURE_STORAGE_DELETE  = 1 << 5,
    FP_DEVICE_FEATURE_STORAGE_CLEAR   = 1 << 6
} FpDeviceFeature;

typedef enum {
    FP_DEVICE_RETRY_GENERAL = 0,
    FP_DEVICE_RETRY_TOO_SHORT,
    FP_DEVICE_RETRY_CENTER_FINGER,
    FP_DEVICE_RETRY_REMOVE_FINGER,
    FP_DEVICE_RETRY_TOO_FAST
} FpDeviceRetry;

typedef enum {
    FP_DEVICE_ERROR_GENERAL = 0,
    FP_DEVICE_ERROR_NOT_SUPPORTED,
    FP_DEVICE_ERROR_NOT_OPEN,
    FP_DEVICE_ERROR_ALREADY_OPEN,
    FP_DEVICE_ERROR_BUSY,
    FP_DEVICE_ERROR_PROTO,
    FP_DEVICE_ERROR_DATA_INVALID,
    FP_DEVICE_ERROR_DATA_NOT_FOUND,
    FP_DEVICE_ERROR_DATA_FULL
} FpDeviceError;

typedef enum {
    FPI_MATCH_ERROR = -1,
    FPI_MATCH_FAIL  = 0,
    FPI_MATCH_SUCCESS = 1
} FpiMatchResult;

typedef enum {
    FP_FINGER_UNKNOWN = 0,
    FP_FINGER_LEFT_THUMB,
    FP_FINGER_LEFT_INDEX,
    FP_FINGER_LEFT_MIDDLE,
    FP_FINGER_LEFT_RING,
    FP_FINGER_LEFT_LITTLE,
    FP_FINGER_RIGHT_THUMB,
    FP_FINGER_RIGHT_INDEX,
    FP_FINGER_RIGHT_MIDDLE,
    FP_FINGER_RIGHT_RING,
    FP_FINGER_RIGHT_LITTLE
} FpFinger;

typedef enum {
    FPI_PRINT_UNDEFINED = 0,
    FPI_PRINT_RAW,
    FPI_PRINT_NBIS
} FpiPrintType;

typedef enum {
    G_IO_ERROR_CANCELLED = 19,
    G_IO_ERROR_FAILED    = 0
} GIOErrorEnum;

#define FP_DEVICE_RETRY  1U
#define FP_DEVICE_ERROR  2U
#define G_IO_ERROR       3U

typedef struct {
    guint16       vid;
    guint16       pid;
    unsigned long driver_data;
} FpIdEntry;

typedef struct {
    uint32_t     ref_count;
    FpiPrintType type;
    FpFinger     finger;
    gboolean     device_stored;
    GVariant    *fpi_data;
    char        *driver;
    char        *device_id;
} FpPrint;

typedef struct _FpDevice FpDevice;

typedef struct {
    const char      *id;
    const char      *full_name;
    FpDeviceType     type;
    const FpIdEntry *id_table;
    FpScanType       scan_type;
    gint             nr_enroll_stages;
    FpDeviceFeature  features;

    void (*probe)(FpDevice *device);
    void (*open)(FpDevice *device);
    void (*close)(FpDevice *device);
    void (*enroll)(FpDevice *device);
    void (*verify)(FpDevice *device);
    void (*identify)(FpDevice *device);
    void (*list)(FpDevice *device);
    void (*delete)(FpDevice *device);
    void (*clear_storage)(FpDevice *device);
    void (*cancel)(FpDevice *device);
} FpDeviceClass;

typedef struct _FpiUsbTransfer FpiUsbTransfer;

typedef void (*FpiUsbTransferCallback)(FpiUsbTransfer *transfer,
                                       FpDevice       *device,
                                       gpointer        user_data,
                                       GError         *error);

struct _FpiUsbTransfer {
    FpDevice               *device;
    guint8                  endpoint;
    gboolean                is_interrupt;
    guint8                 *buffer;
    gsize                   length;
    gssize                  actual_length;
    guint                   timeout_ms;
    GDestroyNotify          free_func;
    FpiUsbTransferCallback  callback;
    gpointer                user_data;
    GCancellable           *cancellable;
};

/* Mock runtime & libfprint internal surface */
struct _FpDevice {
    FpDeviceClass *klass;
    GUsbDevice    *usb_dev;
    unsigned long  driver_data;
    char          *device_id;
    char          *device_name;
    FpPrint       *enroll_print;
    FpPrint       *verify_print;
    GPtrArray     *identify_gallery;
    FpPrint       *delete_print;
    GCancellable   cancellable;
    void          *priv;
};

#define FP_TYPE_DEVICE          ((GType)1)
#define FP_DEVICE(obj)          ((FpDevice *)(obj))
#define FP_DEVICE_CLASS(klass)  ((FpDeviceClass *)(klass))
#define FPI_DEVICE_CLASS_HOOK(c) ((FpDeviceClass *)(c))

#define G_DECLARE_FINAL_TYPE(ModuleObjName, module_obj_name, MODULE, OBJ_NAME, ParentName) \
    typedef struct _##ModuleObjName ModuleObjName; \
    typedef struct { FpDeviceClass parent_class; } ModuleObjName##Class; \
    GType module_obj_name##_get_type(void); \
    static inline ModuleObjName *MODULE##_##OBJ_NAME(gpointer ptr) { \
        return (ModuleObjName *)ptr; \
    }

#define G_DEFINE_TYPE(TypeName, type_name, TYPE_PARENT) \
    static void type_name##_init(TypeName *self); \
    static void type_name##_class_init(TypeName##Class *klass); \
    GType type_name##_get_type(void) { return (GType)&type_name##_class_init; } \
    TypeName *type_name##_mock_new(GUsbDevice *usb_dev, unsigned long driver_data) { \
        TypeName *self = (TypeName *)calloc(1, sizeof(TypeName)); \
        FpDeviceClass *k = (FpDeviceClass *)calloc(1, sizeof(TypeName##Class)); \
        (void)(TYPE_PARENT); \
        type_name##_class_init((TypeName##Class *)k); \
        FP_DEVICE(self)->klass = k; \
        FP_DEVICE(self)->usb_dev = usb_dev; \
        FP_DEVICE(self)->driver_data = driver_data; \
        type_name##_init(self); \
        return self; \
    }

/* Logging helpers */
void fp_dbg(const char *fmt, ...);
void fp_warn(const char *fmt, ...);
void fp_err(const char *fmt, ...);

/* GLib / GError / GVariant / GPtrArray helpers */
GError    *g_error_new(uint32_t domain, int code, const char *fmt, ...);
void       g_error_free(GError *err);
void       g_clear_error(GError **err);
gboolean   g_error_matches(const GError *err, uint32_t domain, int code);

GPtrArray *g_ptr_array_new_with_free_func(GDestroyNotify free_func);
void       g_ptr_array_add(GPtrArray *arr, gpointer data);
void       g_ptr_array_unref(GPtrArray *arr);
gpointer   g_ptr_array_index_fn(const GPtrArray *arr, guint idx);
#define g_ptr_array_index(arr, idx) ((arr)->pdata[(idx)])

GVariant      *g_variant_new_fixed_array(const char *type_str,
                                         gconstpointer elements,
                                         gsize n_elements,
                                         gsize element_size);
gconstpointer  g_variant_get_fixed_array(GVariant *variant,
                                         gsize    *n_elements,
                                         gsize     element_size);
void           g_variant_unref(GVariant *v);
#define G_VARIANT_TYPE_BYTE "y"

/* FpPrint helpers */
FpPrint  *fp_print_new(FpDevice *device);
FpPrint  *g_object_ref_print(FpPrint *p);
void      g_object_unref(gpointer obj);
void      fpi_print_set_type(FpPrint *print, FpiPrintType type);
void      fpi_print_set_device_stored(FpPrint *print, gboolean device_stored);
void      fpi_print_set_fpi_data(FpPrint *print, GVariant *data);
GVariant *fpi_print_get_fpi_data(FpPrint *print);
FpFinger  fp_print_get_finger(FpPrint *print);
void      fp_print_set_finger(FpPrint *print, FpFinger finger);
char     *fpi_print_generate_user_id(FpPrint *print);

/* FpiDevice helpers */
GUsbDevice   *fpi_device_get_usb_device(FpDevice *device);
unsigned long fpi_device_get_driver_data(FpDevice *device);
GCancellable *fpi_device_get_cancellable(FpDevice *device);
GError       *fpi_device_retry_new(FpDeviceRetry retry);
GError       *fpi_device_error_new(FpDeviceError err);
GError       *fpi_device_error_new_msg(FpDeviceError err, const char *fmt, ...);

void fpi_device_probe_complete(FpDevice *device,
                               const char *device_id,
                               const char *device_name,
                               GError *error);
void fpi_device_open_complete(FpDevice *device, GError *error);
void fpi_device_close_complete(FpDevice *device, GError *error);
void fpi_device_get_enroll_data(FpDevice *device, FpPrint **print);
void fpi_device_enroll_progress(FpDevice *device,
                                gint completed_stages,
                                FpPrint *print,
                                GError *error);
void fpi_device_enroll_complete(FpDevice *device, FpPrint *print, GError *error);
void fpi_device_get_verify_data(FpDevice *device, FpPrint **print);
void fpi_device_verify_report(FpDevice *device,
                              FpiMatchResult result,
                              FpPrint *print,
                              GError *error);
void fpi_device_verify_complete(FpDevice *device, GError *error);
void fpi_device_get_identify_data(FpDevice *device, GPtrArray **prints);
void fpi_device_identify_report(FpDevice *device,
                                FpPrint *match,
                                FpPrint *print,
                                GError *error);
void fpi_device_identify_complete(FpDevice *device, GError *error);
void fpi_device_list_complete(FpDevice *device, GPtrArray *prints, GError *error);
void fpi_device_get_delete_data(FpDevice *device, FpPrint **print);
void fpi_device_delete_complete(FpDevice *device, GError *error);
void fpi_device_clear_storage_complete(FpDevice *device, GError *error);

/* GUsb & FpiUsbTransfer helpers */
gboolean g_usb_device_claim_interface(GUsbDevice *self,
                                      gint        interface,
                                      guint       flags,
                                      GError    **error);
gboolean g_usb_device_release_interface(GUsbDevice *self,
                                        gint        interface,
                                        guint       flags,
                                        GError    **error);

FpiUsbTransfer *fpi_usb_transfer_new(FpDevice *device);
void            fpi_usb_transfer_fill_bulk(FpiUsbTransfer *transfer,
                                           guint8          endpoint,
                                           gsize           length);
void            fpi_usb_transfer_fill_interrupt(FpiUsbTransfer *transfer,
                                                guint8          endpoint,
                                                gsize           length);
void            fpi_usb_transfer_submit(FpiUsbTransfer        *transfer,
                                        guint                  timeout_ms,
                                        GCancellable          *cancellable,
                                        FpiUsbTransferCallback callback,
                                        gpointer               user_data);

/* Mock test harness hooks (only in standalone shim) */
typedef struct _Bcm5880MockUsb {
    bool (*claim_iface)(void *ctx, int iface);
    bool (*release_iface)(void *ctx, int iface);
    void (*submit_transfer)(void *ctx, FpiUsbTransfer *transfer);
    void *ctx;
} Bcm5880MockUsb;

typedef struct {
    bool   probe_done;
    bool   open_done;
    bool   close_done;
    bool   enroll_done;
    bool   verify_done;
    bool   identify_done;
    bool   list_done;
    bool   delete_done;
    bool   clear_done;

    int            enroll_stages;
    int            retry_count;
    FpDeviceRetry  last_retry;
    FpiMatchResult last_match;
    FpPrint       *enrolled_print;
    FpPrint       *identified_print;
    GPtrArray     *listed_prints;
    GError        *last_error;
    char          *probe_id;
    char          *probe_name;
} Bcm5880MockCallbacks;

Bcm5880MockCallbacks *bcm5880_mock_callbacks_get(FpDevice *device);
void                  bcm5880_mock_callbacks_reset(FpDevice *device);
void                  bcm5880_mock_usb_attach_sim(GUsbDevice *usb_dev, Bcm5880MockUsb *sim);
GUsbDevice           *bcm5880_mock_usb_device_new(Bcm5880MockUsb *sim);
void                  bcm5880_mock_usb_device_free(GUsbDevice *usb_dev);
void                  bcm5880_mock_device_free(FpDevice *device);

#ifdef __cplusplus
}
#endif

#endif /* HAVE_LIBFPRINT_INTERNAL / HAVE_LIBFPRINT_TOD / BCM5880_STANDALONE_SHIM */

#endif /* FPI_BCM5880_SHIM_H */

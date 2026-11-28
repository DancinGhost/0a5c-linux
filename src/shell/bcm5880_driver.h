/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) libfprint Driver Header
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

#ifndef BCM5880_DRIVER_H
#define BCM5880_DRIVER_H

#include "fpi_bcm5880_shim.h"
#include "../core/bcm5880_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FPI_TYPE_DEVICE_BCM5880 (fpi_device_bcm5880_get_type())

G_DECLARE_FINAL_TYPE(FpiDeviceBcm5880,
                     fpi_device_bcm5880,
                     FPI,
                     DEVICE_BCM5880,
                     FpDevice)

struct _FpiDeviceBcm5880 {
    FpDevice        parent;
    bcm5880_state_t state;
    gboolean        trace_hex;
    guint32         hw_rev;
    guint16         fw_major;
    guint16         fw_minor;
};

#ifdef BCM5880_STANDALONE_SHIM
FpiDeviceBcm5880 *fpi_device_bcm5880_mock_new(GUsbDevice    *usb_dev,
                                              unsigned long  driver_data);
#endif

void bcm5880_dispatch(FpiDeviceBcm5880 *self, const bcm5880_event_t *ev);
void bcm5880_run_effects(FpiDeviceBcm5880      *self,
                         const bcm5880_effect_list_t *effects);

#ifdef __cplusplus
}
#endif

#endif /* BCM5880_DRIVER_H */

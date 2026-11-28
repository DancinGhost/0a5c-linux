/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Broadcom BCM5880 (0a5c:5801) libfprint-2-tod-1 Shared Plugin Entry Point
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

#ifdef HAVE_LIBFPRINT_TOD
GType fpi_tod_shared_driver_get_type(void);

G_MODULE_EXPORT GType
fpi_tod_shared_driver_get_type(void)
{
    return FPI_TYPE_DEVICE_BCM5880;
}
#endif

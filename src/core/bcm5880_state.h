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

#ifndef BCM5880_STATE_H
#define BCM5880_STATE_H

#include "bcm5880_types.h"

#ifdef __cplusplus
extern "C" {
#endif

void bcm5880_state_init(bcm5880_state_t *state, uint32_t quirks);

/*
 * Pure state transition: (prev, event) -> (next, effects)
 * Never mutates *prev; callers may safely pass &state for both prev and next
 * only if they do not inspect prev after, though using distinct structs
 * guarantees value immutability.
 */
void bcm5880_step(const bcm5880_state_t *prev,
                  const bcm5880_event_t *event,
                  bcm5880_state_t       *next,
                  bcm5880_effect_list_t *effects);

#ifdef __cplusplus
}
#endif

#endif /* BCM5880_STATE_H */

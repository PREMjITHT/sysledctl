/* SPDX-License-Identifier: MIT */
/*
 * control_internal.h - Private internal interfaces for SysLED control modules.
 * Not part of the public API.
 */

#ifndef SYSLED_CONTROL_INTERNAL_H
#define SYSLED_CONTROL_INTERNAL_H

#include "sysled/sysled.h"

/* Turn a validated solo (single-channel) LED ON or OFF. */
int sysled_solo_set_state(const sysled_device_t *dev, bool on);

/* Read current ON/OFF state from a solo (single-channel) LED's brightness. */
int sysled_solo_get_state(const sysled_device_t *dev, bool *is_on);

#endif /* SYSLED_CONTROL_INTERNAL_H */

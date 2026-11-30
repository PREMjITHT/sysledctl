/* SPDX-License-Identifier: MIT */
/*
 * control_internal.h - Private internal interfaces for SysLED control modules.
 * Not part of the public API.
 */

#ifndef SYSLED_CONTROL_INTERNAL_H
#define SYSLED_CONTROL_INTERNAL_H

#include "sysled/sysled.h"

/* Effective max_brightness for an LED (falls back to 1 when absent). */
uint32_t sysled_effective_max_brightness(const sysled_device_t *dev);

/* Raw and percentage brightness control for any LED with SYSLED_CAP_BRIGHTNESS. */
int sysled_brightness_set(const sysled_device_t *dev, uint32_t value);
int sysled_brightness_get(const sysled_device_t *dev, uint32_t *value);
int sysled_brightness_set_percent(const sysled_device_t *dev, uint8_t percent);
int sysled_brightness_get_percent(const sysled_device_t *dev, uint8_t *percent);

/* Turn a validated solo (single-channel) LED ON or OFF. */
int sysled_solo_set_state(const sysled_device_t *dev, bool on);

/* Read current ON/OFF state from a solo (single-channel) LED's brightness. */
int sysled_solo_get_state(const sysled_device_t *dev, bool *is_on);

#endif /* SYSLED_CONTROL_INTERNAL_H */

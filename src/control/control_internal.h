/* SPDX-License-Identifier: MIT */
/*
 * control_internal.h - Private internal interfaces for SysLED control modules.
 * Not part of the public API.
 */

#ifndef SYSLED_CONTROL_INTERNAL_H
#define SYSLED_CONTROL_INTERNAL_H

#include "sysled/sysled.h"

/* Shared low-level sysfs attribute I/O helpers (implemented in brightness.c). */
int sysled_ctrl_write_attr(const char *dir, const char *attr, const char *value);
int sysled_ctrl_read_attr(const char *dir, const char *attr,
                          char *buf, size_t buf_size);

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

/* Generic N-channel and RGB multicolour LED control. */
int sysled_multicolor_set_channels(const sysled_device_t *dev,
                                   const uint32_t *values, size_t count);
int sysled_multicolor_get_channels(const sysled_device_t *dev,
                                   uint32_t *values, size_t count);
int sysled_multicolor_set_rgb(const sysled_device_t *dev, sysled_rgb_t rgb);
int sysled_multicolor_get_rgb(const sysled_device_t *dev, sysled_rgb_t *rgb);
int sysled_multicolor_set_state(const sysled_device_t *dev, bool on);
int sysled_multicolor_get_state(const sysled_device_t *dev, bool *is_on);

#endif /* SYSLED_CONTROL_INTERNAL_H */

/* SPDX-License-Identifier: MIT */
/*
 * discovery_internal.h - Private internal interfaces for SysLED discovery
 * and classification modules. Not part of the public API.
 */

#ifndef SYSLED_DISCOVERY_INTERNAL_H
#define SYSLED_DISCOVERY_INTERNAL_H

#include "sysled/sysled.h"

#define SYSLED_DEFAULT_ROOT "/sys/class/leds"

/* Internal context root override (used by unit tests with mock sysfs trees). */
int sysled_ctx_set_root(sysled_ctx_t *ctx, const char *root);
const char *sysled_ctx_get_root(const sysled_ctx_t *ctx);

/* Enumerate and classify all LED devices under @root. */
int sysled_discover_dir(const char *root, sysled_list_t *list);

/* Classify a single discovered LED device (populates type, caps, channels). */
int sysled_classify_device(sysled_device_t *dev);

/* Free all heap allocations owned by a single sysled_device_t. */
void sysled_device_free(sysled_device_t *dev);

#endif /* SYSLED_DISCOVERY_INTERNAL_H */

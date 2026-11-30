/* SPDX-License-Identifier: MIT */
/*
 * solo.c - ON/OFF control for single-channel (solo) Linux LED class devices.
 */

#include "control_internal.h"

static int validate_solo_device(const sysled_device_t *dev)
{
    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;

    if (dev->type != SYSLED_TYPE_SINGLE ||
        !(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
        return SYSLED_ERR_UNSUPPORTED;

    return SYSLED_OK;
}

int sysled_solo_set_state(const sysled_device_t *dev, bool on)
{
    int rc = validate_solo_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    return sysled_brightness_set(dev, on ? sysled_effective_max_brightness(dev) : 0u);
}

int sysled_solo_get_state(const sysled_device_t *dev, bool *is_on)
{
    uint32_t brightness = 0;
    int rc;

    if (!is_on)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_solo_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_brightness_get(dev, &brightness);
    if (rc != SYSLED_OK)
        return rc;

    *is_on = (brightness > 0u);
    return SYSLED_OK;
}

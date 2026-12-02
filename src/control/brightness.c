/* SPDX-License-Identifier: MIT */
/*
 * brightness.c - Raw/percentage brightness and single-channel ON/OFF state.
 */

#include "internal.h"

#include <stdio.h>

static int validate_brightness_device(const sysled_device_t *dev)
{
    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;
    if (!(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
        return SYSLED_ERR_UNSUPPORTED;
    return SYSLED_OK;
}

static int validate_single_device(const sysled_device_t *dev)
{
    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;
    if (dev->type != SYSLED_TYPE_SINGLE ||
        !(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
        return SYSLED_ERR_UNSUPPORTED;
    return SYSLED_OK;
}

uint32_t sysled_effective_max_brightness(const sysled_device_t *dev)
{
    if (dev && (dev->capabilities & SYSLED_CAP_MAX_BRIGHTNESS) &&
        dev->max_brightness > 0u)
        return dev->max_brightness;
    return 1u;
}

int sysled_brightness_set(const sysled_device_t *dev, uint32_t value)
{
    char val[32];
    uint32_t max_br;
    int rc = validate_brightness_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    max_br = sysled_effective_max_brightness(dev);
    if (value > max_br)
        return SYSLED_ERR_OUT_OF_RANGE;

    if (dev->capabilities & SYSLED_CAP_TRIGGER) {
        rc = sysled_sysfs_write(dev->path, "trigger", "none");
        if (rc != SYSLED_OK)
            return rc;
    }

    snprintf(val, sizeof(val), "%u", (unsigned)value);
    return sysled_sysfs_write(dev->path, "brightness", val);
}

int sysled_brightness_get(const sysled_device_t *dev, uint32_t *value)
{
    int rc;

    if (!value)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_brightness_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    return sysled_sysfs_read_u32(dev->path, "brightness", value);
}

int sysled_brightness_set_percent(const sysled_device_t *dev, uint8_t percent)
{
    uint32_t max_br;
    uint32_t raw;
    int rc;

    if (percent > 100u)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_brightness_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    max_br = sysled_effective_max_brightness(dev);
    raw = (uint32_t)(((uint64_t)percent * (uint64_t)max_br + 50u) / 100u);
    return sysled_brightness_set(dev, raw);
}

int sysled_brightness_get_percent(const sysled_device_t *dev, uint8_t *percent)
{
    uint32_t raw = 0;
    uint32_t max_br;
    int rc;

    if (!percent)
        return SYSLED_ERR_INVALID_ARG;

    rc = sysled_brightness_get(dev, &raw);
    if (rc != SYSLED_OK)
        return rc;

    max_br = sysled_effective_max_brightness(dev);
    if (raw > max_br)
        raw = max_br;

    *percent = (uint8_t)(((uint64_t)raw * 100u + (uint64_t)(max_br / 2u)) /
                         (uint64_t)max_br);
    return SYSLED_OK;
}

int sysled_single_set_state(const sysled_device_t *dev, bool on)
{
    int rc = validate_single_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    return sysled_brightness_set(dev, on ? sysled_effective_max_brightness(dev) : 0u);
}

int sysled_single_get_state(const sysled_device_t *dev, bool *is_on)
{
    uint32_t brightness = 0;
    int rc;

    if (!is_on)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_single_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_brightness_get(dev, &brightness);
    if (rc != SYSLED_OK)
        return rc;

    *is_on = (brightness > 0u);
    return SYSLED_OK;
}

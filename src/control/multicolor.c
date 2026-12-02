/* SPDX-License-Identifier: MIT */
/*
 * multicolor.c - Generic N-channel, auto-scaled RGB, named colours, and
 * ON/OFF state control for Linux multicolour LEDs.
 */

#include "internal.h"

#include <stdlib.h>

#define SYSLED_MULTI_BUF_SIZE 4096u

static const sysled_named_color_t k_named_colors[] = {
    { "off",     {   0u,   0u,   0u } },
    { "red",     { 255u,   0u,   0u } },
    { "green",   {   0u, 255u,   0u } },
    { "blue",    {   0u,   0u, 255u } },
    { "yellow",  { 255u, 255u,   0u } },
    { "cyan",    {   0u, 255u, 255u } },
    { "magenta", { 255u,   0u, 255u } },
    { "white",   { 255u, 255u, 255u } },
    { "orange",  { 255u, 128u,   0u } },
    { "amber",   { 255u, 191u,   0u } },
    { "purple",  { 128u,   0u, 255u } },
};

static const size_t k_named_color_count =
    sizeof(k_named_colors) / sizeof(k_named_colors[0]);

static uint32_t scale_u8_to_hw(uint8_t ch8, uint32_t max_br)
{
    return (uint32_t)(((uint64_t)ch8 * (uint64_t)max_br + 127u) / 255u);
}

static uint8_t scale_hw_to_u8(uint32_t raw, uint32_t max_br)
{
    if (raw > max_br)
        raw = max_br;
    return (uint8_t)(((uint64_t)raw * 255u + (uint64_t)(max_br / 2u)) /
                     (uint64_t)max_br);
}

static int validate_multicolor_device(const sysled_device_t *dev)
{
    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;

    if (!(dev->capabilities & SYSLED_CAP_MULTICOLOR) ||
        !(dev->capabilities & SYSLED_CAP_BRIGHTNESS) ||
        dev->channel_count == 0u || !dev->channels)
        return SYSLED_ERR_UNSUPPORTED;

    return SYSLED_OK;
}

static int validate_rgb_device(const sysled_device_t *dev)
{
    int rc = validate_multicolor_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    if (!(dev->capabilities & SYSLED_CAP_RGB))
        return SYSLED_ERR_UNSUPPORTED;

    return SYSLED_OK;
}

int sysled_rgb_from_name(const char *name, sysled_rgb_t *rgb)
{
    if (!name || name[0] == '\0' || !rgb)
        return SYSLED_ERR_INVALID_ARG;

    for (size_t i = 0; i < k_named_color_count; ++i) {
        if (sysled_strcasecmp(name, k_named_colors[i].name) == 0) {
            *rgb = k_named_colors[i].rgb;
            return SYSLED_OK;
        }
    }

    return SYSLED_ERR_INVALID_ARG;
}

const sysled_named_color_t *sysled_named_colors(size_t *count)
{
    if (count)
        *count = k_named_color_count;
    return k_named_colors;
}

static int validate_channel_values(const sysled_device_t *dev,
                                   const uint32_t *values, size_t count,
                                   uint32_t *max_br_out)
{
    uint32_t max_br;
    int rc = validate_multicolor_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    if (!values || count != dev->channel_count)
        return SYSLED_ERR_INVALID_ARG;

    max_br = sysled_effective_max_brightness(dev);
    for (size_t i = 0; i < count; ++i) {
        if (values[i] > max_br)
            return SYSLED_ERR_OUT_OF_RANGE;
    }

    if (max_br_out)
        *max_br_out = max_br;
    return SYSLED_OK;
}

static int write_channels_attr(const sysled_device_t *dev,
                               const uint32_t *values, size_t count)
{
    char *buf = NULL;
    int rc = sysled_format_u32_list(values, count, &buf);

    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_sysfs_write(dev->path, "multi_intensity", buf);
    free(buf);
    return rc;
}

int sysled_multicolor_write_channels(const sysled_device_t *dev,
                                     const uint32_t *values, size_t count)
{
    int rc = validate_channel_values(dev, values, count, NULL);

    if (rc != SYSLED_OK)
        return rc;

    return write_channels_attr(dev, values, count);
}

int sysled_multicolor_set_channels(const sysled_device_t *dev,
                                   const uint32_t *values, size_t count)
{
    uint32_t max_br = 0;
    int rc = validate_channel_values(dev, values, count, &max_br);

    if (rc != SYSLED_OK)
        return rc;

    if (dev->capabilities & SYSLED_CAP_TRIGGER) {
        rc = sysled_sysfs_write(dev->path, "trigger", "none");
        if (rc != SYSLED_OK)
            return rc;
    }

    /* Write multi_intensity before master brightness to avoid colour flicker. */
    rc = write_channels_attr(dev, values, count);
    if (rc != SYSLED_OK)
        return rc;

    return sysled_sysfs_write_u32(dev->path, "brightness",
                                  sysled_channels_any_nonzero(values, count)
                                      ? max_br : 0u);
}

int sysled_multicolor_get_channels(const sysled_device_t *dev,
                                   uint32_t *values, size_t count)
{
    char *buf;
    const char *p;
    size_t parsed = 0;
    int rc = validate_multicolor_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    if (!values || count != dev->channel_count)
        return SYSLED_ERR_INVALID_ARG;

    buf = malloc(SYSLED_MULTI_BUF_SIZE);
    if (!buf)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_sysfs_read(dev->path, "multi_intensity", buf, SYSLED_MULTI_BUF_SIZE);
    if (rc != SYSLED_OK) {
        free(buf);
        return rc;
    }

    p = buf;
    {
        const char *start;
        size_t len;

        while (sysled_next_token(&p, &start, &len)) {
            uint32_t val = 0;

            if (parsed >= count || !sysled_parse_u32_slice(start, len, &val)) {
                free(buf);
                return SYSLED_ERR_IO;
            }
            values[parsed++] = val;
        }
    }

    free(buf);
    return (parsed == count) ? SYSLED_OK : SYSLED_ERR_IO;
}

static int map_rgb_to_channels(const sysled_device_t *dev, sysled_rgb_t rgb,
                               uint32_t **out_vals)
{
    uint32_t max_br;
    uint32_t *vals;
    int rc = validate_rgb_device(dev);

    *out_vals = NULL;
    if (rc != SYSLED_OK)
        return rc;

    vals = calloc(dev->channel_count, sizeof(*vals));
    if (!vals)
        return SYSLED_ERR_NO_MEM;

    max_br = sysled_effective_max_brightness(dev);
    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (sysled_strcasecmp(dev->channels[i], "red") == 0)
            vals[i] = scale_u8_to_hw(rgb.r, max_br);
        else if (sysled_strcasecmp(dev->channels[i], "green") == 0)
            vals[i] = scale_u8_to_hw(rgb.g, max_br);
        else if (sysled_strcasecmp(dev->channels[i], "blue") == 0)
            vals[i] = scale_u8_to_hw(rgb.b, max_br);
    }

    *out_vals = vals;
    return SYSLED_OK;
}

int sysled_multicolor_write_rgb(const sysled_device_t *dev, sysled_rgb_t rgb)
{
    uint32_t *vals = NULL;
    int rc = map_rgb_to_channels(dev, rgb, &vals);

    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_multicolor_write_channels(dev, vals, dev->channel_count);
    free(vals);
    return rc;
}

int sysled_multicolor_set_rgb(const sysled_device_t *dev, sysled_rgb_t rgb)
{
    uint32_t *vals = NULL;
    int rc = map_rgb_to_channels(dev, rgb, &vals);

    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_multicolor_set_channels(dev, vals, dev->channel_count);
    free(vals);
    return rc;
}

int sysled_multicolor_get_rgb(const sysled_device_t *dev, sysled_rgb_t *rgb)
{
    uint32_t max_br;
    uint32_t *vals;
    int found_r = 0;
    int found_g = 0;
    int found_b = 0;
    int rc;

    if (!rgb)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_rgb_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    vals = calloc(dev->channel_count, sizeof(*vals));
    if (!vals)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_multicolor_get_channels(dev, vals, dev->channel_count);
    if (rc != SYSLED_OK) {
        free(vals);
        return rc;
    }

    max_br = sysled_effective_max_brightness(dev);
    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (!found_r && sysled_strcasecmp(dev->channels[i], "red") == 0) {
            rgb->r = scale_hw_to_u8(vals[i], max_br);
            found_r = 1;
        } else if (!found_g && sysled_strcasecmp(dev->channels[i], "green") == 0) {
            rgb->g = scale_hw_to_u8(vals[i], max_br);
            found_g = 1;
        } else if (!found_b && sysled_strcasecmp(dev->channels[i], "blue") == 0) {
            rgb->b = scale_hw_to_u8(vals[i], max_br);
            found_b = 1;
        }
    }

    free(vals);
    return (found_r && found_g && found_b) ? SYSLED_OK : SYSLED_ERR_UNSUPPORTED;
}

int sysled_multicolor_set_state(const sysled_device_t *dev, bool on)
{
    uint32_t max_br;
    uint32_t *vals;
    int rc = validate_multicolor_device(dev);

    if (rc != SYSLED_OK)
        return rc;

    if (!on)
        return sysled_brightness_set(dev, 0u);

    max_br = sysled_effective_max_brightness(dev);
    vals = calloc(dev->channel_count, sizeof(*vals));
    if (!vals)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_multicolor_get_channels(dev, vals, dev->channel_count);
    if (rc != SYSLED_OK) {
        free(vals);
        return rc;
    }

    if (sysled_channels_any_nonzero(vals, dev->channel_count)) {
        free(vals);
        return sysled_brightness_set(dev, max_br);
    }

    for (size_t i = 0; i < dev->channel_count; ++i)
        vals[i] = max_br;

    rc = sysled_multicolor_set_channels(dev, vals, dev->channel_count);
    free(vals);
    return rc;
}

int sysled_multicolor_get_state(const sysled_device_t *dev, bool *is_on)
{
    uint32_t brightness = 0;
    uint32_t *vals;
    int any_nonzero;
    int rc;

    if (!is_on)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_multicolor_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_brightness_get(dev, &brightness);
    if (rc != SYSLED_OK)
        return rc;

    if (brightness == 0u) {
        *is_on = false;
        return SYSLED_OK;
    }

    vals = calloc(dev->channel_count, sizeof(*vals));
    if (!vals)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_multicolor_get_channels(dev, vals, dev->channel_count);
    if (rc != SYSLED_OK) {
        free(vals);
        return rc;
    }

    any_nonzero = sysled_channels_any_nonzero(vals, dev->channel_count);
    free(vals);
    *is_on = any_nonzero ? true : false;
    return SYSLED_OK;
}

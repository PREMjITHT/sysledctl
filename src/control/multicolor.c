/* SPDX-License-Identifier: MIT */
/*
 * multicolor.c - Generic N-channel and RGB control for Linux multicolour LEDs.
 *
 * Uses multi_intensity and master brightness under /sys/class/leds/<name>,
 * mapping RGB channels dynamically according to the multi_index ordering
 * discovered when the LED was opened.
 */

#include "control_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYSLED_MULTI_BUF_SIZE 4096u

static int is_ascii_space(unsigned char c)
{
    return (c == ' ' || c == '\t' || c == '\n' || c == '\r');
}

static unsigned char ascii_tolower(unsigned char c)
{
    if (c >= 'A' && c <= 'Z')
        return (unsigned char)(c + ('a' - 'A'));
    return c;
}

static int ascii_strcasecmp(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        unsigned char ca = ascii_tolower((unsigned char)*a);
        unsigned char cb = ascii_tolower((unsigned char)*b);
        if (ca != cb)
            return (int)ca - (int)cb;
        ++a;
        ++b;
    }
    return (int)ascii_tolower((unsigned char)*a) -
           (int)ascii_tolower((unsigned char)*b);
}

static int parse_u32_token(const char *tok, size_t len, uint32_t *out)
{
    uint64_t acc = 0;

    if (!tok || len == 0)
        return 0;

    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)tok[i];
        if (c < '0' || c > '9')
            return 0;
        acc = acc * 10u + (uint64_t)(c - '0');
        if (acc > UINT32_MAX)
            return 0;
    }

    *out = (uint32_t)acc;
    return 1;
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

int sysled_multicolor_set_channels(const sysled_device_t *dev,
                                   const uint32_t *values, size_t count)
{
    uint32_t max_br;
    int any_nonzero = 0;
    size_t buf_cap;
    size_t pos = 0;
    char *buf;
    char br_str[32];
    int rc;

    rc = validate_multicolor_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    if (!values || count != dev->channel_count)
        return SYSLED_ERR_INVALID_ARG;

    max_br = sysled_effective_max_brightness(dev);
    for (size_t i = 0; i < count; ++i) {
        if (values[i] > max_br)
            return SYSLED_ERR_OUT_OF_RANGE;
        if (values[i] > 0u)
            any_nonzero = 1;
    }

    /* Each uint32_t takes at most 10 digits plus a separator space. */
    if (count > (SIZE_MAX - 1u) / 12u)
        return SYSLED_ERR_NO_MEM;
    buf_cap = count * 12u + 1u;
    buf = malloc(buf_cap);
    if (!buf)
        return SYSLED_ERR_NO_MEM;

    for (size_t i = 0; i < count; ++i) {
        int n = snprintf(buf + pos, buf_cap - pos, "%s%u",
                         (i > 0u) ? " " : "", (unsigned)values[i]);
        if (n < 0 || (size_t)n >= buf_cap - pos) {
            free(buf);
            return SYSLED_ERR_IO;
        }
        pos += (size_t)n;
    }

    if (dev->capabilities & SYSLED_CAP_TRIGGER) {
        rc = sysled_ctrl_write_attr(dev->path, "trigger", "none");
        if (rc != SYSLED_OK) {
            free(buf);
            return rc;
        }
    }

    /* Write multi_intensity before master brightness to avoid colour flicker. */
    rc = sysled_ctrl_write_attr(dev->path, "multi_intensity", buf);
    free(buf);
    if (rc != SYSLED_OK)
        return rc;

    snprintf(br_str, sizeof(br_str), "%u", (unsigned)(any_nonzero ? max_br : 0u));
    return sysled_ctrl_write_attr(dev->path, "brightness", br_str);
}

int sysled_multicolor_get_channels(const sysled_device_t *dev,
                                   uint32_t *values, size_t count)
{
    char *buf;
    const char *p;
    size_t parsed = 0;
    int rc;

    rc = validate_multicolor_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    if (!values || count != dev->channel_count)
        return SYSLED_ERR_INVALID_ARG;

    buf = malloc(SYSLED_MULTI_BUF_SIZE);
    if (!buf)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_ctrl_read_attr(dev->path, "multi_intensity", buf, SYSLED_MULTI_BUF_SIZE);
    if (rc != SYSLED_OK) {
        free(buf);
        return rc;
    }

    p = buf;
    while (*p != '\0') {
        const char *start;
        size_t len;
        uint32_t val = 0;

        while (*p != '\0' && is_ascii_space((unsigned char)*p))
            ++p;
        if (*p == '\0')
            break;

        start = p;
        while (*p != '\0' && !is_ascii_space((unsigned char)*p))
            ++p;
        len = (size_t)(p - start);

        if (parsed >= count || !parse_u32_token(start, len, &val)) {
            free(buf);
            return SYSLED_ERR_IO;
        }
        values[parsed++] = val;
    }

    free(buf);
    if (parsed != count)
        return SYSLED_ERR_IO;

    return SYSLED_OK;
}

int sysled_multicolor_set_rgb(const sysled_device_t *dev, sysled_rgb_t rgb)
{
    uint32_t *vals;
    int rc;

    rc = validate_rgb_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    vals = calloc(dev->channel_count, sizeof(*vals));
    if (!vals)
        return SYSLED_ERR_NO_MEM;

    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (ascii_strcasecmp(dev->channels[i], "red") == 0)
            vals[i] = rgb.r;
        else if (ascii_strcasecmp(dev->channels[i], "green") == 0)
            vals[i] = rgb.g;
        else if (ascii_strcasecmp(dev->channels[i], "blue") == 0)
            vals[i] = rgb.b;
    }

    rc = sysled_multicolor_set_channels(dev, vals, dev->channel_count);
    free(vals);
    return rc;
}

int sysled_multicolor_get_rgb(const sysled_device_t *dev, sysled_rgb_t *rgb)
{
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

    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (!found_r && ascii_strcasecmp(dev->channels[i], "red") == 0) {
            rgb->r = vals[i];
            found_r = 1;
        } else if (!found_g && ascii_strcasecmp(dev->channels[i], "green") == 0) {
            rgb->g = vals[i];
            found_g = 1;
        } else if (!found_b && ascii_strcasecmp(dev->channels[i], "blue") == 0) {
            rgb->b = vals[i];
            found_b = 1;
        }
    }

    free(vals);
    if (!found_r || !found_g || !found_b)
        return SYSLED_ERR_UNSUPPORTED;

    return SYSLED_OK;
}

int sysled_multicolor_set_state(const sysled_device_t *dev, bool on)
{
    uint32_t max_br;
    uint32_t *vals;
    int any_nonzero = 0;
    int rc;

    rc = validate_multicolor_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    if (!on) {
        /* Preserve multi_intensity so a subsequent ON restores the colour. */
        return sysled_brightness_set(dev, 0u);
    }

    max_br = sysled_effective_max_brightness(dev);
    vals = calloc(dev->channel_count, sizeof(*vals));
    if (!vals)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_multicolor_get_channels(dev, vals, dev->channel_count);
    if (rc != SYSLED_OK) {
        free(vals);
        return rc;
    }

    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (vals[i] > 0u) {
            any_nonzero = 1;
            break;
        }
    }

    if (any_nonzero) {
        free(vals);
        return sysled_brightness_set(dev, max_br);
    }

    /* All channels are 0 (e.g. fresh after boot): light all channels at max. */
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
    int any_nonzero = 0;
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

    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (vals[i] > 0u) {
            any_nonzero = 1;
            break;
        }
    }

    free(vals);
    *is_on = any_nonzero ? true : false;
    return SYSLED_OK;
}

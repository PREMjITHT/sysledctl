/* SPDX-License-Identifier: MIT */
/*
 * pattern.c - Kernel-backed LED blinking, predefined patterns, and trigger
 * inspection for both single-channel and multicolour Linux LED devices.
 */

#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYSLED_TRIGGER_BUF_SIZE 4096u

static const sysled_named_pattern_t k_named_patterns[] = {
    { "off",        { SYSLED_PATTERN_OFF,         0u,    0u } },
    { "solid",      { SYSLED_PATTERN_SOLID,       0u,    0u } },
    { "toggle",     { SYSLED_PATTERN_TIMER,     500u,  500u } },
    { "slow-blink", { SYSLED_PATTERN_TIMER,    1000u, 1000u } },
    { "fast-blink", { SYSLED_PATTERN_TIMER,     150u,  150u } },
    { "pulse",      { SYSLED_PATTERN_TIMER,     100u,  900u } },
    { "heartbeat",  { SYSLED_PATTERN_HEARTBEAT,   0u,    0u } },
};

static const size_t k_named_pattern_count =
    sizeof(k_named_patterns) / sizeof(k_named_patterns[0]);

static int is_supported_led(const sysled_device_t *dev)
{
    if (!(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
        return 0;
    if (dev->type == SYSLED_TYPE_SINGLE)
        return 1;
    if ((dev->capabilities & SYSLED_CAP_MULTICOLOR) &&
        dev->channel_count > 0u && dev->channels)
        return 1;
    return 0;
}

static int trigger_is_available(const sysled_device_t *dev, const char *target)
{
    char *buf;
    const char *p;
    size_t target_len;
    int rc;

    if (!(dev->capabilities & SYSLED_CAP_TRIGGER))
        return SYSLED_ERR_UNSUPPORTED;

    buf = malloc(SYSLED_TRIGGER_BUF_SIZE);
    if (!buf)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_sysfs_read(dev->path, "trigger", buf, SYSLED_TRIGGER_BUF_SIZE);
    if (rc != SYSLED_OK) {
        free(buf);
        return rc;
    }

    target_len = strlen(target);
    p = buf;
    while (*p != '\0') {
        const char *start;
        size_t len;

        while (*p != '\0' && sysled_is_space((unsigned char)*p))
            ++p;
        if (*p == '\0')
            break;

        start = p;
        while (*p != '\0' && !sysled_is_space((unsigned char)*p))
            ++p;
        len = (size_t)(p - start);

        if (len >= 2u && start[0] == '[' && start[len - 1u] == ']') {
            ++start;
            len -= 2u;
        }

        if (len == target_len && memcmp(start, target, len) == 0) {
            free(buf);
            return SYSLED_OK;
        }
    }

    free(buf);
    return SYSLED_ERR_UNSUPPORTED;
}

static int resolve_target_brightness(const sysled_device_t *dev, uint32_t *out)
{
    uint32_t max_br = sysled_effective_max_brightness(dev);
    uint32_t cur = 0;
    int rc = sysled_brightness_get(dev, &cur);

    if (rc == SYSLED_OK) {
        *out = (cur > 0u && cur <= max_br) ? cur : max_br;
        return SYSLED_OK;
    }
    if (rc == SYSLED_ERR_IO) {
        *out = max_br;
        return SYSLED_OK;
    }
    return rc;
}

static int format_channels(const uint32_t *vals, size_t count, char **out)
{
    size_t cap;
    size_t pos = 0;
    char *buf;

    *out = NULL;
    if (count > (SIZE_MAX - 1u) / 12u)
        return SYSLED_ERR_NO_MEM;

    cap = count * 12u + 1u;
    buf = malloc(cap);
    if (!buf)
        return SYSLED_ERR_NO_MEM;

    for (size_t i = 0; i < count; ++i) {
        int n = snprintf(buf + pos, cap - pos, "%s%u",
                         (i > 0u) ? " " : "", (unsigned)vals[i]);
        if (n < 0 || (size_t)n >= cap - pos) {
            free(buf);
            return SYSLED_ERR_IO;
        }
        pos += (size_t)n;
    }

    *out = buf;
    return SYSLED_OK;
}

static int prepare_multicolor_buffers(const sysled_device_t *dev,
                                      char **target_str, char **zero_str)
{
    uint32_t max_br = sysled_effective_max_brightness(dev);
    uint32_t *vals;
    int any_nonzero = 0;
    int rc;

    *target_str = NULL;
    if (zero_str)
        *zero_str = NULL;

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

    /* If all channels are 0 (e.g. after boot), light all channels at max. */
    if (!any_nonzero) {
        for (size_t i = 0; i < dev->channel_count; ++i)
            vals[i] = max_br;
    }

    rc = format_channels(vals, dev->channel_count, target_str);
    free(vals);
    if (rc != SYSLED_OK)
        return rc;

    if (zero_str) {
        uint32_t *zeros = calloc(dev->channel_count, sizeof(*zeros));
        if (!zeros) {
            free(*target_str);
            *target_str = NULL;
            return SYSLED_ERR_NO_MEM;
        }
        rc = format_channels(zeros, dev->channel_count, zero_str);
        free(zeros);
        if (rc != SYSLED_OK) {
            free(*target_str);
            *target_str = NULL;
            return rc;
        }
    }

    return SYSLED_OK;
}

static int apply_solid(const sysled_device_t *dev)
{
    uint32_t target_br = 0;
    int rc = resolve_target_brightness(dev, &target_br);

    if (rc != SYSLED_OK)
        return rc;

    if (dev->capabilities & SYSLED_CAP_MULTICOLOR) {
        char *target_str = NULL;
        char br_str[32];

        rc = prepare_multicolor_buffers(dev, &target_str, NULL);
        if (rc != SYSLED_OK)
            return rc;

        if (dev->capabilities & SYSLED_CAP_TRIGGER) {
            rc = sysled_sysfs_write(dev->path, "trigger", "none");
            if (rc != SYSLED_OK) {
                free(target_str);
                return rc;
            }
        }

        rc = sysled_sysfs_write(dev->path, "multi_intensity", target_str);
        free(target_str);
        if (rc != SYSLED_OK)
            return rc;

        snprintf(br_str, sizeof(br_str), "%u", (unsigned)target_br);
        return sysled_sysfs_write(dev->path, "brightness", br_str);
    }

    return sysled_brightness_set(dev, target_br);
}

static int apply_timer(const sysled_device_t *dev,
                       uint32_t delay_on_ms, uint32_t delay_off_ms)
{
    char br_str[32];
    char on_str[32];
    char off_str[32];
    uint32_t target_br = 0;
    int rc;

    if (delay_on_ms == 0u || delay_off_ms == 0u)
        return SYSLED_ERR_INVALID_ARG;

    rc = trigger_is_available(dev, "timer");
    if (rc != SYSLED_OK)
        return rc;

    rc = resolve_target_brightness(dev, &target_br);
    if (rc != SYSLED_OK)
        return rc;

    snprintf(br_str, sizeof(br_str), "%u", (unsigned)target_br);
    snprintf(on_str, sizeof(on_str), "%u", (unsigned)delay_on_ms);
    snprintf(off_str, sizeof(off_str), "%u", (unsigned)delay_off_ms);

    if (dev->capabilities & SYSLED_CAP_MULTICOLOR) {
        char *target_str = NULL;
        char *zero_str = NULL;

        rc = prepare_multicolor_buffers(dev, &target_str, &zero_str);
        if (rc != SYSLED_OK)
            return rc;

        /* Blank multi_intensity while configuring timer trigger and delays. */
        rc = sysled_sysfs_write(dev->path, "multi_intensity", zero_str);
        free(zero_str);
        if (rc != SYSLED_OK) {
            free(target_str);
            return rc;
        }

        rc = sysled_sysfs_write(dev->path, "brightness", br_str);
        if (rc != SYSLED_OK)
            goto restore_multi;

        rc = sysled_sysfs_write(dev->path, "trigger", "timer");
        if (rc != SYSLED_OK)
            goto restore_multi;

        rc = sysled_sysfs_write(dev->path, "delay_on", on_str);
        if (rc != SYSLED_OK)
            goto restore_multi;

        rc = sysled_sysfs_write(dev->path, "delay_off", off_str);
        if (rc != SYSLED_OK)
            goto restore_multi;

        rc = sysled_sysfs_write(dev->path, "multi_intensity", target_str);
        free(target_str);
        return rc;

restore_multi:
        sysled_sysfs_write(dev->path, "multi_intensity", target_str);
        free(target_str);
        return rc;
    }

    /* Single-channel LED: set brightness first so timer uses it as ON level. */
    rc = sysled_sysfs_write(dev->path, "brightness", br_str);
    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_sysfs_write(dev->path, "trigger", "timer");
    if (rc != SYSLED_OK)
        return rc;

    rc = sysled_sysfs_write(dev->path, "delay_on", on_str);
    if (rc != SYSLED_OK)
        return rc;

    return sysled_sysfs_write(dev->path, "delay_off", off_str);
}

static int apply_heartbeat(const sysled_device_t *dev)
{
    char br_str[32];
    uint32_t target_br = 0;
    int rc;

    rc = trigger_is_available(dev, "heartbeat");
    if (rc != SYSLED_OK)
        return rc;

    rc = resolve_target_brightness(dev, &target_br);
    if (rc != SYSLED_OK)
        return rc;

    if (dev->capabilities & SYSLED_CAP_MULTICOLOR) {
        char *target_str = NULL;

        rc = prepare_multicolor_buffers(dev, &target_str, NULL);
        if (rc != SYSLED_OK)
            return rc;

        rc = sysled_sysfs_write(dev->path, "multi_intensity", target_str);
        free(target_str);
        if (rc != SYSLED_OK)
            return rc;
    }

    snprintf(br_str, sizeof(br_str), "%u", (unsigned)target_br);
    rc = sysled_sysfs_write(dev->path, "brightness", br_str);
    if (rc != SYSLED_OK)
        return rc;

    return sysled_sysfs_write(dev->path, "trigger", "heartbeat");
}

int sysled_pattern_from_name(const char *name, sysled_pattern_t *pattern)
{
    if (!name || name[0] == '\0' || !pattern)
        return SYSLED_ERR_INVALID_ARG;

    for (size_t i = 0; i < k_named_pattern_count; ++i) {
        if (sysled_strcasecmp(name, k_named_patterns[i].name) == 0) {
            *pattern = k_named_patterns[i].pattern;
            return SYSLED_OK;
        }
    }

    return SYSLED_ERR_INVALID_ARG;
}

const sysled_named_pattern_t *sysled_named_patterns(size_t *count)
{
    if (count)
        *count = k_named_pattern_count;
    return k_named_patterns;
}

int sysled_trigger_get(const sysled_device_t *dev, char *buf, size_t buf_size)
{
    char *raw;
    char *lb;
    char *rb;
    int rc;

    if (!dev || !dev->path || !buf || buf_size < 2u)
        return SYSLED_ERR_INVALID_ARG;

    if (!(dev->capabilities & SYSLED_CAP_TRIGGER))
        return SYSLED_ERR_UNSUPPORTED;

    raw = malloc(SYSLED_TRIGGER_BUF_SIZE);
    if (!raw)
        return SYSLED_ERR_NO_MEM;

    rc = sysled_sysfs_read(dev->path, "trigger", raw, SYSLED_TRIGGER_BUF_SIZE);
    if (rc != SYSLED_OK) {
        free(raw);
        return rc;
    }

    /* Standard Linux sysfs format highlights the active trigger as [name]. */
    lb = strchr(raw, '[');
    if (lb) {
        rb = strchr(lb + 1, ']');
        if (!rb) {
            free(raw);
            return SYSLED_ERR_IO;
        }
        size_t len = (size_t)(rb - (lb + 1));
        if (len == 0u) {
            free(raw);
            return SYSLED_ERR_IO;
        }
        if (len >= buf_size) {
            free(raw);
            return SYSLED_ERR_OUT_OF_RANGE;
        }
        memcpy(buf, lb + 1, len);
        buf[len] = '\0';
        free(raw);
        return SYSLED_OK;
    }

    /* Fallback for single-token trigger files (e.g. simple mock files). */
    const char *p = raw;
    const char *start;
    size_t len;

    while (*p != '\0' && sysled_is_space((unsigned char)*p))
        ++p;
    start = p;
    while (*p != '\0' && !sysled_is_space((unsigned char)*p))
        ++p;
    len = (size_t)(p - start);

    while (*p != '\0' && sysled_is_space((unsigned char)*p))
        ++p;

    if (len == 0u || *p != '\0') {
        free(raw);
        return SYSLED_ERR_IO;
    }
    if (len >= buf_size) {
        free(raw);
        return SYSLED_ERR_OUT_OF_RANGE;
    }

    memcpy(buf, start, len);
    buf[len] = '\0';
    free(raw);
    return SYSLED_OK;
}

int sysled_pattern_set(const sysled_device_t *dev, sysled_pattern_t pattern)
{
    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;

    if (!is_supported_led(dev))
        return SYSLED_ERR_UNSUPPORTED;

    switch (pattern.mode) {
    case SYSLED_PATTERN_OFF:
        if (dev->capabilities & SYSLED_CAP_MULTICOLOR)
            return sysled_multicolor_set_state(dev, false);
        return sysled_single_set_state(dev, false);

    case SYSLED_PATTERN_SOLID:
        return apply_solid(dev);

    case SYSLED_PATTERN_TIMER:
        return apply_timer(dev, pattern.delay_on_ms, pattern.delay_off_ms);

    case SYSLED_PATTERN_HEARTBEAT:
        return apply_heartbeat(dev);

    default:
        return SYSLED_ERR_INVALID_ARG;
    }
}

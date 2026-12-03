/* SPDX-License-Identifier: MIT */
/*
 * pattern.c - Kernel-backed LED blinking, predefined patterns, and trigger
 * inspection for both single-channel and multicolour Linux LED devices.
 */

#include "internal.h"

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

static int trigger_check(const sysled_device_t *dev, const char *target,
                         int *is_active)
{
    char *buf;
    const char *p;
    size_t target_len;
    int rc;

    if (is_active)
        *is_active = 0;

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
    {
        const char *start;
        size_t len;

        while (sysled_next_token(&p, &start, &len)) {
            int bracketed = 0;

            if (len >= 2u && start[0] == '[' && start[len - 1u] == ']') {
                ++start;
                len -= 2u;
                bracketed = 1;
            }

            if (len == target_len && memcmp(start, target, len) == 0) {
                if (is_active)
                    *is_active = bracketed;
                free(buf);
                return SYSLED_OK;
            }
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

static int prepare_multicolor_buffers(const sysled_device_t *dev,
                                      char **target_str, char **zero_str)
{
    uint32_t max_br = sysled_effective_max_brightness(dev);
    uint32_t *vals;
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

    /* If all channels are 0 (e.g. after boot), light all channels at max. */
    if (!sysled_channels_any_nonzero(vals, dev->channel_count)) {
        for (size_t i = 0; i < dev->channel_count; ++i)
            vals[i] = max_br;
    }

    rc = sysled_format_u32_list(vals, dev->channel_count, target_str);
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
        rc = sysled_format_u32_list(zeros, dev->channel_count, zero_str);
        free(zeros);
        if (rc != SYSLED_OK) {
            free(*target_str);
            *target_str = NULL;
            return rc;
        }
    }

    return SYSLED_OK;
}

static int apply_solid(const sysled_device_t *dev,
                       bool has_explicit_br, uint32_t explicit_br)
{
    uint32_t target_br = explicit_br;
    int rc;

    if (!has_explicit_br) {
        rc = resolve_target_brightness(dev, &target_br);
        if (rc != SYSLED_OK)
            return rc;
    }

    if (dev->capabilities & SYSLED_CAP_MULTICOLOR) {
        char *target_str = NULL;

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

        return sysled_sysfs_write_u32(dev->path, "brightness", target_br);
    }

    return sysled_brightness_set(dev, target_br);
}

static int apply_timer(const sysled_device_t *dev,
                       uint32_t delay_on_ms, uint32_t delay_off_ms,
                       bool has_explicit_br, uint32_t explicit_br)
{
    uint32_t target_br = explicit_br;
    int timer_active = 0;
    int rc;

    if (delay_on_ms == 0u || delay_off_ms == 0u)
        return SYSLED_ERR_INVALID_ARG;

    rc = trigger_check(dev, "timer", &timer_active);
    if (rc != SYSLED_OK)
        return rc;

    /*
     * When activating "timer" from another trigger, resolve target brightness
     * and write brightness + trigger="timer". When "timer" is already active,
     * avoid bouncing trigger="none" -> "timer": on sleeping LED drivers and
     * PREEMPT_RT kernels, timer_trig_deactivate() schedules an async
     * LED_BLINK_DISABLE work item that can wipe delay_on/delay_off to 0 after
     * we write them. Writing a non-zero brightness directly while [timer] is
     * active updates blink_brightness synchronously in the Linux LED core.
     */
    if (!timer_active && !has_explicit_br) {
        rc = resolve_target_brightness(dev, &target_br);
        if (rc != SYSLED_OK)
            return rc;
    }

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

        if (!timer_active) {
            rc = sysled_sysfs_write_u32(dev->path, "brightness", target_br);
            if (rc != SYSLED_OK)
                goto restore_multi;

            rc = sysled_sysfs_write(dev->path, "trigger", "timer");
            if (rc != SYSLED_OK)
                goto restore_multi;
        } else if (has_explicit_br && explicit_br > 0u) {
            rc = sysled_sysfs_write_u32(dev->path, "brightness", explicit_br);
            if (rc != SYSLED_OK)
                goto restore_multi;
        }

        rc = sysled_sysfs_write_u32(dev->path, "delay_on", delay_on_ms);
        if (rc != SYSLED_OK)
            goto restore_multi;

        rc = sysled_sysfs_write_u32(dev->path, "delay_off", delay_off_ms);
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

    if (!timer_active) {
        rc = sysled_sysfs_write_u32(dev->path, "brightness", target_br);
        if (rc != SYSLED_OK)
            return rc;

        rc = sysled_sysfs_write(dev->path, "trigger", "timer");
        if (rc != SYSLED_OK)
            return rc;
    } else if (has_explicit_br && explicit_br > 0u) {
        rc = sysled_sysfs_write_u32(dev->path, "brightness", explicit_br);
        if (rc != SYSLED_OK)
            return rc;
    }

    rc = sysled_sysfs_write_u32(dev->path, "delay_on", delay_on_ms);
    if (rc != SYSLED_OK)
        return rc;

    return sysled_sysfs_write_u32(dev->path, "delay_off", delay_off_ms);
}

static int apply_heartbeat(const sysled_device_t *dev,
                           bool has_explicit_br, uint32_t explicit_br)
{
    uint32_t target_br = explicit_br;
    int rc;

    rc = trigger_check(dev, "heartbeat", NULL);
    if (rc != SYSLED_OK)
        return rc;

    if (!has_explicit_br) {
        rc = resolve_target_brightness(dev, &target_br);
        if (rc != SYSLED_OK)
            return rc;
    }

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

    rc = sysled_sysfs_write_u32(dev->path, "brightness", target_br);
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

int sysled_pattern_set_with_brightness(const sysled_device_t *dev,
                                       sysled_pattern_t pattern,
                                       bool has_explicit_br,
                                       uint32_t explicit_br)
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
        return apply_solid(dev, has_explicit_br, explicit_br);

    case SYSLED_PATTERN_TIMER:
        return apply_timer(dev, pattern.delay_on_ms, pattern.delay_off_ms,
                           has_explicit_br, explicit_br);

    case SYSLED_PATTERN_HEARTBEAT:
        return apply_heartbeat(dev, has_explicit_br, explicit_br);

    default:
        return SYSLED_ERR_INVALID_ARG;
    }
}

int sysled_pattern_set(const sysled_device_t *dev, sysled_pattern_t pattern)
{
    return sysled_pattern_set_with_brightness(dev, pattern, false, 0u);
}

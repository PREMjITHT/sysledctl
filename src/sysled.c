/* SPDX-License-Identifier: MIT */
/*
 * sysled.c - Public API entry points and lifecycle management for SysLED.
 */

#define _POSIX_C_SOURCE 200809L

#include "internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct sysled_ctx {
    char *sysfs_root;
};

struct sysled_handle {
    sysled_device_t info;
};

static int is_valid_led_name(const char *name)
{
    if (!name || name[0] == '\0')
        return 0;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return 0;
    if (strchr(name, '/') != NULL)
        return 0;
    return 1;
}

int sysled_init(sysled_ctx_t **ctx)
{
    sysled_ctx_t *instance;

    if (!ctx)
        return SYSLED_ERR_INVALID_ARG;

    *ctx = NULL;

    instance = calloc(1u, sizeof(*instance));
    if (!instance)
        return SYSLED_ERR_NO_MEM;

    instance->sysfs_root = sysled_strdup(SYSLED_DEFAULT_ROOT);
    if (!instance->sysfs_root) {
        free(instance);
        return SYSLED_ERR_NO_MEM;
    }

    *ctx = instance;
    return SYSLED_OK;
}

void sysled_cleanup(sysled_ctx_t *ctx)
{
    if (!ctx)
        return;

    free(ctx->sysfs_root);
    free(ctx);
}

int sysled_ctx_set_root(sysled_ctx_t *ctx, const char *root)
{
    char *copy;

    if (!ctx || !root || root[0] == '\0')
        return SYSLED_ERR_INVALID_ARG;

    copy = sysled_strdup(root);
    if (!copy)
        return SYSLED_ERR_NO_MEM;

    free(ctx->sysfs_root);
    ctx->sysfs_root = copy;
    return SYSLED_OK;
}

const char *sysled_ctx_get_root(const sysled_ctx_t *ctx)
{
    return ctx ? ctx->sysfs_root : NULL;
}

int sysled_discover(sysled_ctx_t *ctx, sysled_list_t *list)
{
    if (!ctx || !list)
        return SYSLED_ERR_INVALID_ARG;

    return sysled_discover_dir(ctx->sysfs_root, list);
}

void sysled_list_free(sysled_list_t *list)
{
    if (!list)
        return;

    if (list->items) {
        for (size_t i = 0; i < list->count; ++i)
            sysled_device_free(&list->items[i]);
        free(list->items);
    }

    list->items = NULL;
    list->count = 0;
}

int sysled_open(sysled_ctx_t *ctx, const char *name, sysled_t **led)
{
    struct stat st;
    sysled_t *handle;
    char *path;
    int rc;

    if (!ctx || !led || !is_valid_led_name(name))
        return SYSLED_ERR_INVALID_ARG;

    *led = NULL;

    path = sysled_path_join(ctx->sysfs_root, name);
    if (!path)
        return SYSLED_ERR_NO_MEM;

    if (stat(path, &st) != 0) {
        int err = errno;
        free(path);
        return sysled_map_errno(err);
    }
    if (!S_ISDIR(st.st_mode)) {
        free(path);
        return SYSLED_ERR_NOT_FOUND;
    }

    handle = calloc(1u, sizeof(*handle));
    if (!handle) {
        free(path);
        return SYSLED_ERR_NO_MEM;
    }

    handle->info.path = path;
    handle->info.name = sysled_strdup(name);
    if (!handle->info.name) {
        sysled_device_free(&handle->info);
        free(handle);
        return SYSLED_ERR_NO_MEM;
    }

    rc = sysled_classify_device(&handle->info);
    if (rc != SYSLED_OK) {
        sysled_device_free(&handle->info);
        free(handle);
        return rc;
    }

    *led = handle;
    return SYSLED_OK;
}

void sysled_close(sysled_t *led)
{
    if (!led)
        return;

    sysled_device_free(&led->info);
    free(led);
}

const sysled_device_t *sysled_get_info(const sysled_t *led)
{
    return led ? &led->info : NULL;
}

int sysled_set_state(sysled_t *led, bool on)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    if (led->info.capabilities & SYSLED_CAP_MULTICOLOR)
        return sysled_multicolor_set_state(&led->info, on);
    return sysled_single_set_state(&led->info, on);
}

int sysled_get_state(const sysled_t *led, bool *is_on)
{
    if (!led || !is_on)
        return SYSLED_ERR_INVALID_ARG;
    if (led->info.capabilities & SYSLED_CAP_MULTICOLOR)
        return sysled_multicolor_get_state(&led->info, is_on);
    return sysled_single_get_state(&led->info, is_on);
}

int sysled_set_brightness(sysled_t *led, uint32_t value)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_brightness_set(&led->info, value);
}

int sysled_get_brightness(const sysled_t *led, uint32_t *value)
{
    if (!led || !value)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_brightness_get(&led->info, value);
}

int sysled_set_brightness_percent(sysled_t *led, uint8_t percent)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_brightness_set_percent(&led->info, percent);
}

int sysled_get_brightness_percent(const sysled_t *led, uint8_t *percent)
{
    if (!led || !percent)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_brightness_get_percent(&led->info, percent);
}

int sysled_set_channels(sysled_t *led, const uint32_t *values, size_t count)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_multicolor_set_channels(&led->info, values, count);
}

int sysled_get_channels(const sysled_t *led, uint32_t *values, size_t count)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_multicolor_get_channels(&led->info, values, count);
}

int sysled_set_rgb(sysled_t *led, sysled_rgb_t rgb)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_multicolor_set_rgb(&led->info, rgb);
}

int sysled_get_rgb(const sysled_t *led, sysled_rgb_t *rgb)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_multicolor_get_rgb(&led->info, rgb);
}

int sysled_set_pattern(sysled_t *led, sysled_pattern_t pattern)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    return sysled_pattern_set(&led->info, pattern);
}

static uint32_t scale_val(uint32_t val, uint32_t num, uint32_t den)
{
    uint32_t scaled;

    if (val == 0u || num == 0u)
        return 0u;

    scaled = (uint32_t)(((uint64_t)val * (uint64_t)num + (uint64_t)(den / 2u)) /
                        (uint64_t)den);
    return (scaled == 0u) ? 1u : scaled;
}

int sysled_apply(sysled_t *led, const sysled_config_t *cfg)
{
    const sysled_device_t *dev;
    uint32_t max_br;
    bool has_br;
    bool has_color;
    int rc;

    if (!led || !cfg)
        return SYSLED_ERR_INVALID_ARG;

    has_br = cfg->has_brightness || cfg->has_brightness_pct;
    has_color = cfg->has_rgb || cfg->has_channels;

    if (!cfg->has_state && !has_br && !has_color && !cfg->has_pattern)
        return SYSLED_ERR_INVALID_ARG;
    if (cfg->has_brightness && cfg->has_brightness_pct)
        return SYSLED_ERR_INVALID_ARG;
    if (cfg->has_rgb && cfg->has_channels)
        return SYSLED_ERR_INVALID_ARG;
    if (cfg->has_state && cfg->has_pattern)
        return SYSLED_ERR_INVALID_ARG;

    dev = &led->info;
    max_br = sysled_effective_max_brightness(dev);

    /* Validate all requested fields before mutating any sysfs attribute. */
    if (cfg->has_rgb && !(dev->capabilities & SYSLED_CAP_RGB))
        return SYSLED_ERR_UNSUPPORTED;

    if (cfg->has_channels) {
        if (!(dev->capabilities & SYSLED_CAP_MULTICOLOR))
            return SYSLED_ERR_UNSUPPORTED;
        if (!cfg->channels || cfg->channel_count != dev->channel_count)
            return SYSLED_ERR_INVALID_ARG;
        for (size_t i = 0; i < cfg->channel_count; ++i) {
            if (cfg->channels[i] > max_br)
                return SYSLED_ERR_OUT_OF_RANGE;
        }
    }

    if (cfg->has_brightness) {
        if (!(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
            return SYSLED_ERR_UNSUPPORTED;
        if (cfg->brightness > max_br)
            return SYSLED_ERR_OUT_OF_RANGE;
    }

    if (cfg->has_brightness_pct) {
        if (!(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
            return SYSLED_ERR_UNSUPPORTED;
        if (cfg->brightness_pct > 100u)
            return SYSLED_ERR_INVALID_ARG;
    }

    if (cfg->has_pattern &&
        cfg->pattern.mode == SYSLED_PATTERN_TIMER &&
        (cfg->pattern.delay_on_ms == 0u || cfg->pattern.delay_off_ms == 0u))
        return SYSLED_ERR_INVALID_ARG;

    /* Explicit OFF state: optionally update channels, then turn off. */
    if (cfg->has_state && !cfg->state) {
        if (cfg->has_rgb) {
            rc = sysled_multicolor_write_rgb(dev, cfg->rgb);
            if (rc != SYSLED_OK)
                return rc;
        } else if (cfg->has_channels) {
            rc = sysled_multicolor_write_channels(dev, cfg->channels,
                                                  cfg->channel_count);
            if (rc != SYSLED_OK)
                return rc;
        }
        return sysled_set_state(led, false);
    }

    /*
     * Linux kernel's heartbeat trigger always drives master brightness to
     * max_brightness on every beat. For multicolour LEDs, bake the requested
     * brightness into multi_intensity so heartbeat visibly dims.
     */
    bool scale_for_heartbeat = cfg->has_pattern &&
                               cfg->pattern.mode == SYSLED_PATTERN_HEARTBEAT &&
                               has_br &&
                               (dev->capabilities & SYSLED_CAP_MULTICOLOR);
    uint32_t hb_br = max_br;

    if (scale_for_heartbeat) {
        hb_br = cfg->has_brightness
                    ? cfg->brightness
                    : (uint32_t)(((uint64_t)cfg->brightness_pct * (uint64_t)max_br + 50u) / 100u);
        if (hb_br == 0u)
            return sysled_set_state(led, false);
    }

    /* Step 1: Apply colour/channels first (without flashing if brightness/pattern follows). */
    if (cfg->has_rgb) {
        sysled_rgb_t rgb = cfg->rgb;
        if (scale_for_heartbeat) {
            rgb.r = (uint8_t)scale_val(rgb.r, hb_br, max_br);
            rgb.g = (uint8_t)scale_val(rgb.g, hb_br, max_br);
            rgb.b = (uint8_t)scale_val(rgb.b, hb_br, max_br);
        }
        rc = (has_br || cfg->has_pattern)
                 ? sysled_multicolor_write_rgb(dev, rgb)
                 : sysled_multicolor_set_rgb(dev, rgb);
        if (rc != SYSLED_OK)
            return rc;
    } else if (cfg->has_channels) {
        if (scale_for_heartbeat) {
            uint32_t *scaled = calloc(cfg->channel_count, sizeof(*scaled));
            if (!scaled)
                return SYSLED_ERR_NO_MEM;
            for (size_t i = 0; i < cfg->channel_count; ++i)
                scaled[i] = scale_val(cfg->channels[i], hb_br, max_br);
            rc = sysled_multicolor_write_channels(dev, scaled, cfg->channel_count);
            free(scaled);
        } else {
            rc = (has_br || cfg->has_pattern)
                     ? sysled_multicolor_write_channels(dev, cfg->channels,
                                                        cfg->channel_count)
                     : sysled_multicolor_set_channels(dev, cfg->channels,
                                                      cfg->channel_count);
        }
        if (rc != SYSLED_OK)
            return rc;
    }

    /* Step 2: Apply brightness. */
    if (has_br) {
        if (cfg->has_state && cfg->state && !has_color &&
            (dev->capabilities & SYSLED_CAP_MULTICOLOR)) {
            rc = sysled_multicolor_set_state(dev, true);
            if (rc != SYSLED_OK)
                return rc;
        }
        if (cfg->has_pattern) {
            /*
             * Write target brightness directly without writing trigger="none"
             * first; Step 3 (sysled_pattern_set) configures the target trigger
             * while preserving this brightness level.
             */
            uint32_t raw_br = cfg->has_brightness
                                  ? cfg->brightness
                                  : (uint32_t)(((uint64_t)cfg->brightness_pct *
                                                (uint64_t)max_br + 50u) / 100u);
            char br_str[32];
            snprintf(br_str, sizeof(br_str), "%u", (unsigned)raw_br);
            rc = sysled_sysfs_write(dev->path, "brightness", br_str);
        } else {
            rc = cfg->has_brightness
                     ? sysled_brightness_set(dev, cfg->brightness)
                     : sysled_brightness_set_percent(dev, cfg->brightness_pct);
        }
        if (rc != SYSLED_OK)
            return rc;
    }

    /* Step 3: Apply pattern (preserves the colour and brightness written above). */
    if (cfg->has_pattern)
        return sysled_pattern_set(dev, cfg->pattern);

    /* Step 4: Standalone ON state (when neither colour nor brightness was set). */
    if (cfg->has_state && cfg->state && !has_color && !has_br)
        return sysled_set_state(led, true);

    return SYSLED_OK;
}

const char *sysled_strerror(int err)
{
    switch (err) {
    case SYSLED_OK:
        return "Success";
    case SYSLED_ERR_INVALID_ARG:
        return "Invalid argument";
    case SYSLED_ERR_NO_MEM:
        return "Out of memory";
    case SYSLED_ERR_NOT_FOUND:
        return "Sysfs LED directory not found";
    case SYSLED_ERR_PERMISSION:
        return "Permission denied";
    case SYSLED_ERR_IO:
        return "I/O error";
    case SYSLED_ERR_UNSUPPORTED:
        return "Operation not supported for this LED type";
    case SYSLED_ERR_OUT_OF_RANGE:
        return "Value out of range";
    default:
        return "Unknown error";
    }
}

const char *sysled_type_name(sysled_type_t type)
{
    switch (type) {
    case SYSLED_TYPE_UNKNOWN:
        return "unknown";
    case SYSLED_TYPE_SINGLE:
        return "single";
    case SYSLED_TYPE_RGB:
        return "rgb";
    case SYSLED_TYPE_MULTICOLOR:
        return "multicolor";
    default:
        return "unknown";
    }
}

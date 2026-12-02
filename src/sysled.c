/* SPDX-License-Identifier: MIT */
/*
 * sysled.c - Core entry points and lifecycle management for SysLED.
 */

#define _POSIX_C_SOURCE 200809L

#include "control/control_internal.h"
#include "discovery/discovery_internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct sysled_ctx {
    char *sysfs_root;
};

struct sysled_handle {
    sysled_device_t info;
};

static char *dup_str(const char *s)
{
    size_t len = strlen(s);
    char *copy = malloc(len + 1u);

    if (!copy)
        return NULL;
    memcpy(copy, s, len + 1u);
    return copy;
}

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

static char *join_root_and_name(const char *root, const char *name)
{
    size_t root_len = strlen(root);
    size_t name_len = strlen(name);

    while (root_len > 1u && root[root_len - 1u] == '/')
        --root_len;

    int need_sep = (root_len > 0 && root[root_len - 1u] != '/') ? 1 : 0;
    size_t total = root_len + (size_t)need_sep + name_len + 1u;
    char *path = malloc(total);

    if (!path)
        return NULL;

    memcpy(path, root, root_len);
    if (need_sep)
        path[root_len] = '/';
    memcpy(path + root_len + (size_t)need_sep, name, name_len);
    path[total - 1u] = '\0';
    return path;
}

static int map_stat_errno(int err)
{
    switch (err) {
    case ENOENT:
    case ENOTDIR:
        return SYSLED_ERR_NOT_FOUND;
    case EACCES:
    case EPERM:
        return SYSLED_ERR_PERMISSION;
    case ENOMEM:
        return SYSLED_ERR_NO_MEM;
    default:
        return SYSLED_ERR_IO;
    }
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

    instance->sysfs_root = dup_str(SYSLED_DEFAULT_ROOT);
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

    copy = dup_str(root);
    if (!copy)
        return SYSLED_ERR_NO_MEM;

    free(ctx->sysfs_root);
    ctx->sysfs_root = copy;
    return SYSLED_OK;
}

const char *sysled_ctx_get_root(const sysled_ctx_t *ctx)
{
    if (!ctx)
        return NULL;
    return ctx->sysfs_root;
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

    path = join_root_and_name(ctx->sysfs_root, name);
    if (!path)
        return SYSLED_ERR_NO_MEM;

    if (stat(path, &st) != 0) {
        int err = errno;
        free(path);
        return map_stat_errno(err);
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
    handle->info.name = dup_str(name);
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
    if (!led)
        return NULL;
    return &led->info;
}

int sysled_set_state(sysled_t *led, bool on)
{
    if (!led)
        return SYSLED_ERR_INVALID_ARG;
    if (led->info.capabilities & SYSLED_CAP_MULTICOLOR)
        return sysled_multicolor_set_state(&led->info, on);
    return sysled_solo_set_state(&led->info, on);
}

int sysled_on(sysled_t *led)
{
    return sysled_set_state(led, true);
}

int sysled_off(sysled_t *led)
{
    return sysled_set_state(led, false);
}

int sysled_get_state(const sysled_t *led, bool *is_on)
{
    if (!led || !is_on)
        return SYSLED_ERR_INVALID_ARG;
    if (led->info.capabilities & SYSLED_CAP_MULTICOLOR)
        return sysled_multicolor_get_state(&led->info, is_on);
    return sysled_solo_get_state(&led->info, is_on);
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
        return "Brightness value out of range";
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

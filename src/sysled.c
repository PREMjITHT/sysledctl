/* SPDX-License-Identifier: MIT */
/*
 * sysled.c - Core entry points and lifecycle management for SysLED.
 */

#include "discovery/discovery_internal.h"

#include <stdlib.h>
#include <string.h>

struct sysled_ctx {
    char *sysfs_root;
};

static char *dup_root(const char *root)
{
    size_t len = strlen(root);
    char *copy = malloc(len + 1u);

    if (!copy)
        return NULL;
    memcpy(copy, root, len + 1u);
    return copy;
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

    instance->sysfs_root = dup_root(SYSLED_DEFAULT_ROOT);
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

    copy = dup_root(root);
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

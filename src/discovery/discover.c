/* SPDX-License-Identifier: MIT */
/*
 * discover.c - Dynamic enumeration of Linux LED class devices under sysfs.
 */

#define _POSIX_C_SOURCE 200809L

#include "internal.h"

#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int cmp_device_by_name(const void *lhs, const void *rhs)
{
    const sysled_device_t *a = (const sysled_device_t *)lhs;
    const sysled_device_t *b = (const sysled_device_t *)rhs;

    return strcmp(a->name, b->name);
}

void sysled_device_free(sysled_device_t *dev)
{
    if (!dev)
        return;

    free(dev->name);
    free(dev->path);

    if (dev->channels) {
        for (size_t i = 0; i < dev->channel_count; ++i)
            free(dev->channels[i]);
        free(dev->channels);
    }

    memset(dev, 0, sizeof(*dev));
}

int sysled_discover_dir(const char *root, sysled_list_t *list)
{
    DIR *dir;
    struct dirent *entry;
    size_t capacity = 0;

    if (!root || root[0] == '\0' || !list)
        return SYSLED_ERR_INVALID_ARG;

    list->items = NULL;
    list->count = 0;

    dir = opendir(root);
    if (!dir)
        return sysled_map_errno(errno);

    for (;;) {
        struct stat st;
        sysled_device_t dev;
        int rc;

        errno = 0;
        entry = readdir(dir);
        if (!entry) {
            if (errno != 0) {
                closedir(dir);
                sysled_list_free(list);
                return SYSLED_ERR_IO;
            }
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        memset(&dev, 0, sizeof(dev));
        dev.path = sysled_path_join(root, entry->d_name);
        if (!dev.path) {
            closedir(dir);
            sysled_list_free(list);
            return SYSLED_ERR_NO_MEM;
        }

        /* Follow symlinks (Linux /sys/class/leds entries are symlinks). */
        if (stat(dev.path, &st) != 0) {
            int err = errno;
            free(dev.path);
            if (err == ENOENT || err == ENOTDIR || err == EACCES || err == EPERM)
                continue;
            closedir(dir);
            sysled_list_free(list);
            return SYSLED_ERR_IO;
        }

        if (!S_ISDIR(st.st_mode)) {
            free(dev.path);
            continue;
        }

        dev.name = sysled_strdup(entry->d_name);
        if (!dev.name) {
            free(dev.path);
            closedir(dir);
            sysled_list_free(list);
            return SYSLED_ERR_NO_MEM;
        }

        rc = sysled_classify_device(&dev);
        if (rc == SYSLED_ERR_NOT_FOUND) {
            /* Device disappeared (hot-unplugged) between stat() and classify. */
            sysled_device_free(&dev);
            continue;
        }
        if (rc != SYSLED_OK) {
            sysled_device_free(&dev);
            closedir(dir);
            sysled_list_free(list);
            return rc;
        }

        if (list->count == capacity) {
            size_t new_cap = (capacity == 0u) ? 8u : capacity * 2u;
            sysled_device_t *tmp = realloc(list->items, new_cap * sizeof(*tmp));
            if (!tmp) {
                sysled_device_free(&dev);
                closedir(dir);
                sysled_list_free(list);
                return SYSLED_ERR_NO_MEM;
            }
            list->items = tmp;
            capacity = new_cap;
        }

        list->items[list->count++] = dev;
    }

    closedir(dir);

    if (list->count > 1u)
        qsort(list->items, list->count, sizeof(*list->items), cmp_device_by_name);

    return SYSLED_OK;
}

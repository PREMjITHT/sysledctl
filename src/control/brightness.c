/* SPDX-License-Identifier: MIT */
/*
 * brightness.c - Raw and percentage brightness control for Linux LED devices.
 */

#define _POSIX_C_SOURCE 200809L

#include "control_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

static int is_ascii_space(unsigned char c)
{
    return (c == ' ' || c == '\t' || c == '\n' || c == '\r');
}

static int map_sysfs_errno(int err)
{
    switch (err) {
    case ENOENT:
    case ENOTDIR:
        return SYSLED_ERR_NOT_FOUND;
    case EACCES:
    case EPERM:
    case EROFS:
        return SYSLED_ERR_PERMISSION;
    case ENOMEM:
        return SYSLED_ERR_NO_MEM;
    default:
        return SYSLED_ERR_IO;
    }
}

static char *join_attr_path(const char *dir, const char *attr)
{
    size_t dir_len = strlen(dir);
    size_t attr_len = strlen(attr);
    int need_sep = (dir_len > 0 && dir[dir_len - 1u] != '/') ? 1 : 0;
    size_t total = dir_len + (size_t)need_sep + attr_len + 1u;
    char *path = malloc(total);

    if (!path)
        return NULL;

    memcpy(path, dir, dir_len);
    if (need_sep)
        path[dir_len] = '/';
    memcpy(path + dir_len + (size_t)need_sep, attr, attr_len);
    path[total - 1u] = '\0';
    return path;
}

int sysled_ctrl_write_attr(const char *dir, const char *attr, const char *value)
{
    char *path = join_attr_path(dir, attr);
    size_t len;
    ssize_t ret;
    int fd;
    int saved_errno;

    if (!path)
        return SYSLED_ERR_NO_MEM;

    fd = open(path, O_WRONLY | O_TRUNC | O_CLOEXEC);
    saved_errno = errno;
    free(path);
    if (fd < 0)
        return map_sysfs_errno(saved_errno);

    len = strlen(value);
    do {
        ret = write(fd, value, len);
    } while (ret < 0 && errno == EINTR);

    saved_errno = errno;
    close(fd);

    if (ret < 0)
        return map_sysfs_errno(saved_errno);
    if ((size_t)ret != len)
        return SYSLED_ERR_IO;

    return SYSLED_OK;
}

int sysled_ctrl_read_attr(const char *dir, const char *attr,
                          char *buf, size_t buf_size)
{
    char *path;
    size_t used = 0;
    int fd;
    int saved_errno;

    if (!buf || buf_size < 2u)
        return SYSLED_ERR_INVALID_ARG;

    path = join_attr_path(dir, attr);
    if (!path)
        return SYSLED_ERR_NO_MEM;

    fd = open(path, O_RDONLY | O_CLOEXEC);
    saved_errno = errno;
    free(path);
    if (fd < 0)
        return map_sysfs_errno(saved_errno);

    while (used < buf_size - 1u) {
        ssize_t n = read(fd, buf + used, (buf_size - 1u) - used);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            saved_errno = errno;
            close(fd);
            return map_sysfs_errno(saved_errno);
        }
        if (n == 0)
            break;
        used += (size_t)n;
    }

    close(fd);
    buf[used] = '\0';
    return SYSLED_OK;
}

static int parse_single_u32(const char *text, uint32_t *out)
{
    const char *p = text;
    const char *start;
    size_t len;
    uint64_t acc = 0;

    while (*p != '\0' && is_ascii_space((unsigned char)*p))
        ++p;
    start = p;
    while (*p != '\0' && !is_ascii_space((unsigned char)*p))
        ++p;
    len = (size_t)(p - start);

    while (*p != '\0' && is_ascii_space((unsigned char)*p))
        ++p;
    if (*p != '\0' || len == 0)
        return 0;

    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)start[i];
        if (c < '0' || c > '9')
            return 0;
        acc = acc * 10u + (uint64_t)(c - '0');
        if (acc > UINT32_MAX)
            return 0;
    }

    *out = (uint32_t)acc;
    return 1;
}

static int read_attr_u32(const char *dir, const char *attr, uint32_t *out)
{
    char buf[64];
    int rc = sysled_ctrl_read_attr(dir, attr, buf, sizeof(buf));

    if (rc != SYSLED_OK)
        return rc;

    if (!parse_single_u32(buf, out))
        return SYSLED_ERR_IO;

    return SYSLED_OK;
}

static int validate_brightness_device(const sysled_device_t *dev)
{
    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;
    if (!(dev->capabilities & SYSLED_CAP_BRIGHTNESS))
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
    int rc;

    rc = validate_brightness_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    max_br = sysled_effective_max_brightness(dev);
    if (value > max_br)
        return SYSLED_ERR_OUT_OF_RANGE;

    /* Reset any active kernel trigger so steady brightness is not overridden. */
    if (dev->capabilities & SYSLED_CAP_TRIGGER) {
        rc = sysled_ctrl_write_attr(dev->path, "trigger", "none");
        if (rc != SYSLED_OK)
            return rc;
    }

    snprintf(val, sizeof(val), "%u", (unsigned)value);
    return sysled_ctrl_write_attr(dev->path, "brightness", val);
}

int sysled_brightness_get(const sysled_device_t *dev, uint32_t *value)
{
    int rc;

    if (!value)
        return SYSLED_ERR_INVALID_ARG;

    rc = validate_brightness_device(dev);
    if (rc != SYSLED_OK)
        return rc;

    return read_attr_u32(dev->path, "brightness", value);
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

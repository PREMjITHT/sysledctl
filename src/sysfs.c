/* SPDX-License-Identifier: MIT */
/*
 * sysfs.c - Shared string, path, token, formatting, and sysfs I/O helpers.
 */

#define _POSIX_C_SOURCE 200809L

#include "internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

static unsigned char ascii_tolower(unsigned char c)
{
    if (c >= 'A' && c <= 'Z')
        return (unsigned char)(c + ('a' - 'A'));
    return c;
}

int sysled_is_space(unsigned char c)
{
    return (c == ' ' || c == '\t' || c == '\n' || c == '\r');
}

int sysled_next_token(const char **cursor, const char **tok, size_t *len)
{
    const char *p = *cursor;
    const char *start;

    while (*p != '\0' && sysled_is_space((unsigned char)*p))
        ++p;
    if (*p == '\0') {
        *cursor = p;
        return 0;
    }

    start = p;
    while (*p != '\0' && !sysled_is_space((unsigned char)*p))
        ++p;

    *tok = start;
    *len = (size_t)(p - start);
    *cursor = p;
    return 1;
}

int sysled_strcasecmp(const char *a, const char *b)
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

char *sysled_strdup(const char *s)
{
    size_t len = strlen(s);
    char *copy = malloc(len + 1u);

    if (!copy)
        return NULL;
    memcpy(copy, s, len + 1u);
    return copy;
}

char *sysled_path_join(const char *dir, const char *child)
{
    size_t dir_len = strlen(dir);
    size_t child_len = strlen(child);

    while (dir_len > 1u && dir[dir_len - 1u] == '/')
        --dir_len;

    int need_sep = (dir_len > 0u && dir[dir_len - 1u] != '/') ? 1 : 0;
    size_t total = dir_len + (size_t)need_sep + child_len + 1u;
    char *path = malloc(total);

    if (!path)
        return NULL;

    memcpy(path, dir, dir_len);
    if (need_sep)
        path[dir_len] = '/';
    memcpy(path + dir_len + (size_t)need_sep, child, child_len);
    path[total - 1u] = '\0';
    return path;
}

int sysled_map_errno(int err)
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

int sysled_parse_u32_slice(const char *tok, size_t len, uint32_t *out)
{
    uint64_t acc = 0;

    if (!tok || len == 0u)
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

int sysled_parse_u32(const char *text, uint32_t *out)
{
    const char *p = text;
    const char *tok = NULL;
    size_t len = 0;

    if (!text || !out)
        return 0;

    if (!sysled_next_token(&p, &tok, &len))
        return 0;

    while (*p != '\0' && sysled_is_space((unsigned char)*p))
        ++p;
    if (*p != '\0')
        return 0;

    return sysled_parse_u32_slice(tok, len, out);
}

int sysled_format_u32_list(const uint32_t *vals, size_t count, char **out)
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

int sysled_channels_any_nonzero(const uint32_t *vals, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (vals[i] > 0u)
            return 1;
    }
    return 0;
}

uint32_t sysled_percent_to_raw(uint8_t percent, uint32_t max_br)
{
    return (uint32_t)(((uint64_t)percent * (uint64_t)max_br + 50u) / 100u);
}

int sysled_sysfs_write(const char *dir, const char *attr, const char *value)
{
    char *path = sysled_path_join(dir, attr);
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
        return sysled_map_errno(saved_errno);

    /* Sysfs attributes expect the entire value in a single write() syscall. */
    len = strlen(value);
    do {
        ret = write(fd, value, len);
    } while (ret < 0 && errno == EINTR);

    saved_errno = errno;
    close(fd);

    if (ret < 0)
        return sysled_map_errno(saved_errno);
    if ((size_t)ret != len)
        return SYSLED_ERR_IO;

    return SYSLED_OK;
}

int sysled_sysfs_write_u32(const char *dir, const char *attr, uint32_t value)
{
    char buf[32];

    snprintf(buf, sizeof(buf), "%u", (unsigned)value);
    return sysled_sysfs_write(dir, attr, buf);
}

int sysled_sysfs_read(const char *dir, const char *attr,
                      char *buf, size_t buf_size)
{
    char *path;
    size_t used = 0;
    int fd;
    int saved_errno;

    if (!buf || buf_size < 2u)
        return SYSLED_ERR_INVALID_ARG;

    path = sysled_path_join(dir, attr);
    if (!path)
        return SYSLED_ERR_NO_MEM;

    fd = open(path, O_RDONLY | O_CLOEXEC);
    saved_errno = errno;
    free(path);
    if (fd < 0)
        return sysled_map_errno(saved_errno);

    while (used < buf_size - 1u) {
        ssize_t n = read(fd, buf + used, (buf_size - 1u) - used);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            saved_errno = errno;
            close(fd);
            return sysled_map_errno(saved_errno);
        }
        if (n == 0)
            break;
        used += (size_t)n;
    }

    close(fd);
    buf[used] = '\0';
    return SYSLED_OK;
}

int sysled_sysfs_read_u32(const char *dir, const char *attr, uint32_t *out)
{
    char buf[64];
    int rc = sysled_sysfs_read(dir, attr, buf, sizeof(buf));

    if (rc != SYSLED_OK)
        return rc;

    if (!sysled_parse_u32(buf, out))
        return SYSLED_ERR_IO;

    return SYSLED_OK;
}

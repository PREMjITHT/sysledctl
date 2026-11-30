/* SPDX-License-Identifier: MIT */
/*
 * classify.c - Classify discovered Linux LED class devices from sysfs attributes.
 *
 * Inspects standard LED class attributes (brightness, max_brightness, trigger)
 * and multicolour attributes (multi_index, multi_intensity). Validates channel
 * metadata strictly before assigning multicolour or RGB capabilities.
 */

#define _POSIX_C_SOURCE 200809L

#include "discovery_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define SYSLED_ATTR_MAX_BYTES 4096u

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

static char *join_attr_path(const char *dir, const char *attr)
{
    size_t dir_len = strlen(dir);
    size_t attr_len = strlen(attr);
    int need_sep = (dir_len > 0 && dir[dir_len - 1] != '/') ? 1 : 0;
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

static int device_dir_exists(const char *dir_path)
{
    struct stat st;

    if (stat(dir_path, &st) == 0 && S_ISDIR(st.st_mode))
        return 1;
    return 0;
}

/**
 * check_attr_exists() - Check whether @dir/@attr exists as a regular file.
 *
 * Sets *exists to 1 if present (including permission-restricted paths), 0 if absent.
 */
static int check_attr_exists(const char *dir, const char *attr, int *exists)
{
    struct stat st;
    char *path = join_attr_path(dir, attr);

    if (!path)
        return SYSLED_ERR_NO_MEM;

    if (stat(path, &st) == 0) {
        free(path);
        *exists = S_ISREG(st.st_mode) ? 1 : 0;
        return SYSLED_OK;
    }

    int err = errno;
    free(path);

    if (err == ENOENT || err == ENOTDIR) {
        *exists = 0;
        return SYSLED_OK;
    }
    if (err == EACCES || err == EPERM) {
        *exists = 1;
        return SYSLED_ERR_PERMISSION;
    }
    *exists = 0;
    return SYSLED_ERR_IO;
}

/**
 * read_attr_text() - Read a small sysfs attribute file into a NUL-terminated buffer.
 */
static int read_attr_text(const char *dir, const char *attr, char **out_buf)
{
    char *path;
    char *buf;
    size_t used = 0;
    int fd;

    *out_buf = NULL;
    path = join_attr_path(dir, attr);
    if (!path)
        return SYSLED_ERR_NO_MEM;

    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        int err = errno;
        free(path);
        if (err == ENOENT || err == ENOTDIR)
            return SYSLED_ERR_NOT_FOUND;
        if (err == EACCES || err == EPERM)
            return SYSLED_ERR_PERMISSION;
        return SYSLED_ERR_IO;
    }
    free(path);

    buf = malloc(SYSLED_ATTR_MAX_BYTES + 1u);
    if (!buf) {
        close(fd);
        return SYSLED_ERR_NO_MEM;
    }

    while (used < SYSLED_ATTR_MAX_BYTES) {
        ssize_t n = read(fd, buf + used, SYSLED_ATTR_MAX_BYTES - used);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            free(buf);
            close(fd);
            return SYSLED_ERR_IO;
        }
        if (n == 0)
            break;
        used += (size_t)n;
    }

    close(fd);
    buf[used] = '\0';
    *out_buf = buf;
    return SYSLED_OK;
}

/**
 * parse_u32_token() - Strictly parse an unsigned base-10 integer slice.
 */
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

static int parse_single_u32(const char *text, uint32_t *out)
{
    const char *p = text;
    const char *start;
    size_t len;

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

    return parse_u32_token(start, len, out);
}

static int is_valid_channel_name(const char *tok, size_t len)
{
    if (!tok || len == 0)
        return 0;

    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)tok[i];
        int is_alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        int is_digit = (c >= '0' && c <= '9');
        if (!is_alpha && !is_digit && c != '_' && c != '-')
            return 0;
    }
    return 1;
}

static void free_string_array(char **arr, size_t count)
{
    if (!arr)
        return;
    for (size_t i = 0; i < count; ++i)
        free(arr[i]);
    free(arr);
}

/**
 * parse_multi_index() - Tokenize and validate multi_index channel names.
 *
 * Returns SYSLED_OK if >= 1 valid channel names were parsed,
 * SYSLED_ERR_INVALID_ARG if empty or malformed, or SYSLED_ERR_NO_MEM on OOM.
 */
static int parse_multi_index(const char *text, char ***channels_out, size_t *count_out)
{
    char **channels = NULL;
    size_t count = 0;
    size_t cap = 0;
    const char *p = text;

    *channels_out = NULL;
    *count_out = 0;

    while (*p != '\0') {
        const char *start;
        size_t len;
        char *copy;

        while (*p != '\0' && is_ascii_space((unsigned char)*p))
            ++p;
        if (*p == '\0')
            break;

        start = p;
        while (*p != '\0' && !is_ascii_space((unsigned char)*p))
            ++p;
        len = (size_t)(p - start);

        if (!is_valid_channel_name(start, len)) {
            free_string_array(channels, count);
            return SYSLED_ERR_INVALID_ARG;
        }

        if (count == cap) {
            size_t new_cap = (cap == 0) ? 4u : cap * 2u;
            char **tmp = realloc(channels, new_cap * sizeof(*tmp));
            if (!tmp) {
                free_string_array(channels, count);
                return SYSLED_ERR_NO_MEM;
            }
            channels = tmp;
            cap = new_cap;
        }

        copy = malloc(len + 1u);
        if (!copy) {
            free_string_array(channels, count);
            return SYSLED_ERR_NO_MEM;
        }
        memcpy(copy, start, len);
        copy[len] = '\0';
        channels[count++] = copy;
    }

    if (count == 0) {
        free(channels);
        return SYSLED_ERR_INVALID_ARG;
    }

    *channels_out = channels;
    *count_out = count;
    return SYSLED_OK;
}

/**
 * validate_multi_intensity() - Validate multi_intensity numeric tokens and count.
 */
static int validate_multi_intensity(const char *text, size_t *count_out)
{
    size_t count = 0;
    const char *p = text;

    *count_out = 0;

    while (*p != '\0') {
        const char *start;
        size_t len;
        uint32_t dummy = 0;

        while (*p != '\0' && is_ascii_space((unsigned char)*p))
            ++p;
        if (*p == '\0')
            break;

        start = p;
        while (*p != '\0' && !is_ascii_space((unsigned char)*p))
            ++p;
        len = (size_t)(p - start);

        if (!parse_u32_token(start, len, &dummy))
            return SYSLED_ERR_INVALID_ARG;
        ++count;
    }

    if (count == 0)
        return SYSLED_ERR_INVALID_ARG;

    *count_out = count;
    return SYSLED_OK;
}

int sysled_classify_device(sysled_device_t *dev)
{
    int has_brightness = 0;
    int has_trigger = 0;
    int has_multi_index = 0;
    int has_multi_intensity = 0;
    char *max_br_text = NULL;
    int rc;

    if (!dev || !dev->path)
        return SYSLED_ERR_INVALID_ARG;

    dev->type = SYSLED_TYPE_UNKNOWN;
    dev->capabilities = SYSLED_CAP_NONE;
    dev->max_brightness = 0;
    dev->channels = NULL;
    dev->channel_count = 0;

    if (!device_dir_exists(dev->path))
        return SYSLED_ERR_NOT_FOUND;

    rc = check_attr_exists(dev->path, "brightness", &has_brightness);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;
    if (has_brightness)
        dev->capabilities |= SYSLED_CAP_BRIGHTNESS;

    rc = check_attr_exists(dev->path, "trigger", &has_trigger);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;
    if (has_trigger)
        dev->capabilities |= SYSLED_CAP_TRIGGER;

    rc = read_attr_text(dev->path, "max_brightness", &max_br_text);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;
    if (rc == SYSLED_OK && max_br_text) {
        uint32_t val = 0;
        if (parse_single_u32(max_br_text, &val) && val > 0) {
            dev->max_brightness = val;
            dev->capabilities |= SYSLED_CAP_MAX_BRIGHTNESS;
        }
        free(max_br_text);
    }

    rc = check_attr_exists(dev->path, "multi_index", &has_multi_index);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;

    rc = check_attr_exists(dev->path, "multi_intensity", &has_multi_intensity);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;

    /* If the LED vanished while probing attributes, report NOT_FOUND so discover skips it. */
    if (!device_dir_exists(dev->path))
        return SYSLED_ERR_NOT_FOUND;

    /* Case 1: No multicolour attributes present. */
    if (!has_multi_index && !has_multi_intensity) {
        dev->type = (dev->capabilities & SYSLED_CAP_BRIGHTNESS)
                        ? SYSLED_TYPE_SINGLE
                        : SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    /* Case 2: Incomplete multicolour metadata (only one attribute present or no brightness). */
    if (!has_multi_index || !has_multi_intensity ||
        !(dev->capabilities & SYSLED_CAP_BRIGHTNESS)) {
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    /* Case 3: Both multi_index and multi_intensity exist; read and validate strictly. */
    char *index_text = NULL;
    char *intensity_text = NULL;
    char **channels = NULL;
    size_t index_count = 0;
    size_t intensity_count = 0;

    rc = read_attr_text(dev->path, "multi_index", &index_text);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;
    if (rc != SYSLED_OK) {
        if (!device_dir_exists(dev->path))
            return SYSLED_ERR_NOT_FOUND;
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    rc = read_attr_text(dev->path, "multi_intensity", &intensity_text);
    if (rc == SYSLED_ERR_NO_MEM) {
        free(index_text);
        return rc;
    }
    if (rc != SYSLED_OK) {
        free(index_text);
        if (!device_dir_exists(dev->path))
            return SYSLED_ERR_NOT_FOUND;
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    rc = parse_multi_index(index_text, &channels, &index_count);
    free(index_text);
    if (rc == SYSLED_ERR_NO_MEM) {
        free(intensity_text);
        return rc;
    }
    if (rc != SYSLED_OK) {
        free(intensity_text);
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    rc = validate_multi_intensity(intensity_text, &intensity_count);
    free(intensity_text);
    if (rc != SYSLED_OK || index_count != intensity_count) {
        free_string_array(channels, index_count);
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    /* Multicolour metadata is complete and consistent. */
    dev->channels = channels;
    dev->channel_count = index_count;
    dev->capabilities |= SYSLED_CAP_MULTICOLOR;

    size_t red_cnt = 0;
    size_t green_cnt = 0;
    size_t blue_cnt = 0;

    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (ascii_strcasecmp(dev->channels[i], "red") == 0)
            ++red_cnt;
        else if (ascii_strcasecmp(dev->channels[i], "green") == 0)
            ++green_cnt;
        else if (ascii_strcasecmp(dev->channels[i], "blue") == 0)
            ++blue_cnt;
    }

    if (red_cnt > 0 && green_cnt > 0 && blue_cnt > 0)
        dev->capabilities |= SYSLED_CAP_RGB;

    if (dev->channel_count == 3u &&
        red_cnt == 1u && green_cnt == 1u && blue_cnt == 1u) {
        dev->type = SYSLED_TYPE_RGB;
    } else {
        dev->type = SYSLED_TYPE_MULTICOLOR;
    }

    return SYSLED_OK;
}

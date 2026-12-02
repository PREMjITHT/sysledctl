/* SPDX-License-Identifier: MIT */
/*
 * classify.c - Classify discovered Linux LED class devices from sysfs attributes.
 */

#define _POSIX_C_SOURCE 200809L

#include "internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SYSLED_ATTR_BUF_SIZE 4096u

static int device_dir_exists(const char *dir_path)
{
    struct stat st;

    return (stat(dir_path, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
}

static int check_attr_exists(const char *dir, const char *attr, int *exists)
{
    struct stat st;
    char *path = sysled_path_join(dir, attr);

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

static int is_valid_channel_name(const char *tok, size_t len)
{
    if (!tok || len == 0u)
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

        while (*p != '\0' && sysled_is_space((unsigned char)*p))
            ++p;
        if (*p == '\0')
            break;

        start = p;
        while (*p != '\0' && !sysled_is_space((unsigned char)*p))
            ++p;
        len = (size_t)(p - start);

        if (!is_valid_channel_name(start, len)) {
            free_string_array(channels, count);
            return SYSLED_ERR_INVALID_ARG;
        }

        if (count == cap) {
            size_t new_cap = (cap == 0u) ? 4u : cap * 2u;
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

    if (count == 0u) {
        free(channels);
        return SYSLED_ERR_INVALID_ARG;
    }

    *channels_out = channels;
    *count_out = count;
    return SYSLED_OK;
}

static int validate_multi_intensity(const char *text, size_t *count_out)
{
    size_t count = 0;
    const char *p = text;

    *count_out = 0;

    while (*p != '\0') {
        const char *start;
        size_t len;
        uint32_t dummy = 0;

        while (*p != '\0' && sysled_is_space((unsigned char)*p))
            ++p;
        if (*p == '\0')
            break;

        start = p;
        while (*p != '\0' && !sysled_is_space((unsigned char)*p))
            ++p;
        len = (size_t)(p - start);

        if (!sysled_parse_u32_slice(start, len, &dummy))
            return SYSLED_ERR_INVALID_ARG;
        ++count;
    }

    if (count == 0u)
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
    uint32_t max_br = 0;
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

    rc = sysled_sysfs_read_u32(dev->path, "max_brightness", &max_br);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;
    if (rc == SYSLED_OK && max_br > 0u) {
        dev->max_brightness = max_br;
        dev->capabilities |= SYSLED_CAP_MAX_BRIGHTNESS;
    }

    rc = check_attr_exists(dev->path, "multi_index", &has_multi_index);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;

    rc = check_attr_exists(dev->path, "multi_intensity", &has_multi_intensity);
    if (rc == SYSLED_ERR_NO_MEM)
        return rc;

    if (!device_dir_exists(dev->path))
        return SYSLED_ERR_NOT_FOUND;

    if (!has_multi_index && !has_multi_intensity) {
        dev->type = (dev->capabilities & SYSLED_CAP_BRIGHTNESS)
                        ? SYSLED_TYPE_SINGLE
                        : SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    if (!has_multi_index || !has_multi_intensity ||
        !(dev->capabilities & SYSLED_CAP_BRIGHTNESS)) {
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    char *index_text = malloc(SYSLED_ATTR_BUF_SIZE);
    char *intensity_text = malloc(SYSLED_ATTR_BUF_SIZE);
    if (!index_text || !intensity_text) {
        free(index_text);
        free(intensity_text);
        return SYSLED_ERR_NO_MEM;
    }

    rc = sysled_sysfs_read(dev->path, "multi_index", index_text, SYSLED_ATTR_BUF_SIZE);
    if (rc == SYSLED_OK)
        rc = sysled_sysfs_read(dev->path, "multi_intensity",
                               intensity_text, SYSLED_ATTR_BUF_SIZE);
    if (rc != SYSLED_OK) {
        free(index_text);
        free(intensity_text);
        if (rc == SYSLED_ERR_NO_MEM)
            return rc;
        if (!device_dir_exists(dev->path))
            return SYSLED_ERR_NOT_FOUND;
        dev->type = SYSLED_TYPE_UNKNOWN;
        return SYSLED_OK;
    }

    char **channels = NULL;
    size_t index_count = 0;
    size_t intensity_count = 0;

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

    dev->channels = channels;
    dev->channel_count = index_count;
    dev->capabilities |= SYSLED_CAP_MULTICOLOR;

    size_t red_cnt = 0;
    size_t green_cnt = 0;
    size_t blue_cnt = 0;

    for (size_t i = 0; i < dev->channel_count; ++i) {
        if (sysled_strcasecmp(dev->channels[i], "red") == 0)
            ++red_cnt;
        else if (sysled_strcasecmp(dev->channels[i], "green") == 0)
            ++green_cnt;
        else if (sysled_strcasecmp(dev->channels[i], "blue") == 0)
            ++blue_cnt;
    }

    if (red_cnt > 0u && green_cnt > 0u && blue_cnt > 0u)
        dev->capabilities |= SYSLED_CAP_RGB;

    dev->type = (dev->channel_count == 3u &&
                 red_cnt == 1u && green_cnt == 1u && blue_cnt == 1u)
                    ? SYSLED_TYPE_RGB
                    : SYSLED_TYPE_MULTICOLOR;

    return SYSLED_OK;
}

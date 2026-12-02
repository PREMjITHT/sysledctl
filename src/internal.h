/* SPDX-License-Identifier: MIT */
/*
 * internal.h - Private internal interfaces shared across SysLED modules.
 * Not part of the public API.
 */

#ifndef SYSLED_INTERNAL_H
#define SYSLED_INTERNAL_H

#include "sysled/sysled.h"

#define SYSLED_DEFAULT_ROOT "/sys/class/leds"

/* Shared low-level utilities & sysfs I/O (src/sysfs.c). */
int      sysled_is_space(unsigned char c);
int      sysled_next_token(const char **cursor, const char **tok, size_t *len);
int      sysled_strcasecmp(const char *a, const char *b);
char    *sysled_strdup(const char *s);
char    *sysled_path_join(const char *dir, const char *child);
int      sysled_map_errno(int err);
int      sysled_parse_u32_slice(const char *tok, size_t len, uint32_t *out);
int      sysled_parse_u32(const char *text, uint32_t *out);
int      sysled_format_u32_list(const uint32_t *vals, size_t count, char **out);
int      sysled_channels_any_nonzero(const uint32_t *vals, size_t count);
uint32_t sysled_percent_to_raw(uint8_t percent, uint32_t max_br);
int      sysled_sysfs_write(const char *dir, const char *attr, const char *value);
int      sysled_sysfs_write_u32(const char *dir, const char *attr, uint32_t value);
int      sysled_sysfs_read(const char *dir, const char *attr,
                           char *buf, size_t buf_size);
int      sysled_sysfs_read_u32(const char *dir, const char *attr, uint32_t *out);

/* Internal context root override (used by mock-sysfs unit tests). */
int         sysled_ctx_set_root(sysled_ctx_t *ctx, const char *root);
const char *sysled_ctx_get_root(const sysled_ctx_t *ctx);

/* Discovery & classification (src/discovery/). */
int  sysled_discover_dir(const char *root, sysled_list_t *list);
int  sysled_classify_device(sysled_device_t *dev);
void sysled_device_free(sysled_device_t *dev);

/* Brightness & single-channel state (src/control/brightness.c). */
uint32_t sysled_effective_max_brightness(const sysled_device_t *dev);
int sysled_brightness_set(const sysled_device_t *dev, uint32_t value);
int sysled_brightness_get(const sysled_device_t *dev, uint32_t *value);
int sysled_brightness_set_percent(const sysled_device_t *dev, uint8_t percent);
int sysled_brightness_get_percent(const sysled_device_t *dev, uint8_t *percent);
int sysled_single_set_state(const sysled_device_t *dev, bool on);
int sysled_single_get_state(const sysled_device_t *dev, bool *is_on);

/* Multicolour, RGB & state (src/control/multicolor.c). */
int sysled_multicolor_set_channels(const sysled_device_t *dev,
                                   const uint32_t *values, size_t count);
int sysled_multicolor_get_channels(const sysled_device_t *dev,
                                   uint32_t *values, size_t count);
int sysled_multicolor_set_rgb(const sysled_device_t *dev, sysled_rgb_t rgb);
int sysled_multicolor_get_rgb(const sysled_device_t *dev, sysled_rgb_t *rgb);
int sysled_multicolor_write_channels(const sysled_device_t *dev,
                                     const uint32_t *values, size_t count);
int sysled_multicolor_write_rgb(const sysled_device_t *dev, sysled_rgb_t rgb);
int sysled_multicolor_set_state(const sysled_device_t *dev, bool on);
int sysled_multicolor_get_state(const sysled_device_t *dev, bool *is_on);

/* Pattern control (src/control/pattern.c). */
int sysled_pattern_set(const sysled_device_t *dev, sysled_pattern_t pattern);
int sysled_pattern_set_with_brightness(const sysled_device_t *dev,
                                       sysled_pattern_t pattern,
                                       bool has_explicit_br,
                                       uint32_t explicit_br);

#endif /* SYSLED_INTERNAL_H */

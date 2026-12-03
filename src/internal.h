/* SPDX-License-Identifier: MIT */
/**
 * @file internal.h
 * @brief Private internal interfaces shared across libsysled modules.
 *
 * All symbols declared here have hidden visibility in the shared library and
 * are not part of the public ABI.
 */

#ifndef SYSLED_INTERNAL_H
#define SYSLED_INTERNAL_H

#include "sysled/sysled.h"

/** @brief Default Linux sysfs LED class root directory. */
#define SYSLED_DEFAULT_ROOT "/sys/class/leds"

/* --------------------------------------------------------------------------
 * Shared low-level utilities & sysfs I/O (src/sysfs.c)
 * -------------------------------------------------------------------------- */

/** @brief Locale-independent ASCII whitespace test (returns 1 or 0). */
int sysled_is_space(unsigned char c);

/**
 * @brief Advance @p *cursor past leading whitespace to the next token.
 * @return 1 if a non-empty token was found (setting @p *tok and @p *len), 0 at end.
 */
int sysled_next_token(const char **cursor, const char **tok, size_t *len);

/** @brief Locale-independent ASCII case-insensitive string comparison. */
int sysled_strcasecmp(const char *a, const char *b);

/** @brief Duplicate a NUL-terminated string; caller must free() result. */
char *sysled_strdup(const char *s);

/** @brief Join @p dir and @p child with a single '/'; caller must free() result. */
char *sysled_path_join(const char *dir, const char *child);

/** @brief Translate a POSIX errno value into a ::sysled_err_t code. */
int sysled_map_errno(int err);

/** @brief Parse an unsigned 32-bit decimal slice (returns 1 on success, 0 on error). */
int sysled_parse_u32_slice(const char *tok, size_t len, uint32_t *out);

/** @brief Parse a single unsigned 32-bit decimal token with optional whitespace (returns 1/0). */
int sysled_parse_u32(const char *text, uint32_t *out);

/** @brief Format a uint32_t array as space-separated text; caller must free() @p *out. */
int sysled_format_u32_list(const uint32_t *vals, size_t count, char **out);

/** @brief Return 1 if any element in @p vals[0..count-1] is non-zero, else 0. */
int sysled_channels_any_nonzero(const uint32_t *vals, size_t count);

/** @brief Convert percentage (0..100) to rounded raw brightness (0..@p max_br). */
uint32_t sysled_percent_to_raw(uint8_t percent, uint32_t max_br);

/** @brief Write @p value string to sysfs attribute `@p dir/@p attr`. */
int sysled_sysfs_write(const char *dir, const char *attr, const char *value);

/** @brief Format @p value as unsigned decimal and write to `@p dir/@p attr`. */
int sysled_sysfs_write_u32(const char *dir, const char *attr, uint32_t value);

/** @brief Read up to `@p buf_size - 1` bytes of `@p dir/@p attr` and NUL-terminate. */
int sysled_sysfs_read(const char *dir, const char *attr,
                      char *buf, size_t buf_size);

/** @brief Read and parse an unsigned 32-bit decimal sysfs attribute. */
int sysled_sysfs_read_u32(const char *dir, const char *attr, uint32_t *out);

/* --------------------------------------------------------------------------
 * Internal context root override (used by mock-sysfs unit tests)
 * -------------------------------------------------------------------------- */

/** @brief Override the sysfs root directory on @p ctx (for mock-sysfs tests). */
int sysled_ctx_set_root(sysled_ctx_t *ctx, const char *root);

/** @brief Return the active sysfs root directory configured on @p ctx. */
const char *sysled_ctx_get_root(const sysled_ctx_t *ctx);

/* --------------------------------------------------------------------------
 * Discovery & classification (src/discovery/)
 * -------------------------------------------------------------------------- */

/** @brief Scan @p root, classify each LED directory, and return a name-sorted list. */
int sysled_discover_dir(const char *root, sysled_list_t *list);

/** @brief Probe sysfs attributes under @p dev->path and populate type/capabilities/channels. */
int sysled_classify_device(sysled_device_t *dev);

/** @brief Free all heap-owned fields inside @p dev and zero the struct. */
void sysled_device_free(sysled_device_t *dev);

/* --------------------------------------------------------------------------
 * Brightness & single-channel state (src/control/brightness.c)
 * -------------------------------------------------------------------------- */

/** @brief Return @p dev->max_brightness if valid (> 0), else fallback 1. */
uint32_t sysled_effective_max_brightness(const sysled_device_t *dev);

/** @brief Reset trigger to "none" (if supported) and write raw brightness. */
int sysled_brightness_set(const sysled_device_t *dev, uint32_t value);

/** @brief Read raw brightness from sysfs. */
int sysled_brightness_get(const sysled_device_t *dev, uint32_t *value);

/** @brief Set brightness from a percentage (0..100). */
int sysled_brightness_set_percent(const sysled_device_t *dev, uint8_t percent);

/** @brief Read brightness as a rounded percentage (0..100). */
int sysled_brightness_get_percent(const sysled_device_t *dev, uint8_t *percent);

/** @brief Set ON/OFF state for a single-channel LED. */
int sysled_single_set_state(const sysled_device_t *dev, bool on);

/** @brief Query ON/OFF state for a single-channel LED. */
int sysled_single_get_state(const sysled_device_t *dev, bool *is_on);

/* --------------------------------------------------------------------------
 * Multicolour, RGB & state (src/control/multicolor.c)
 * -------------------------------------------------------------------------- */

/** @brief Write trigger="none", multi_intensity, and master brightness atomically. */
int sysled_multicolor_set_channels(const sysled_device_t *dev,
                                   const uint32_t *values, size_t count);

/** @brief Read current multi_intensity values in multi_index order. */
int sysled_multicolor_get_channels(const sysled_device_t *dev,
                                   uint32_t *values, size_t count);

/** @brief Map 8-bit RGB to hardware channels and apply with master brightness. */
int sysled_multicolor_set_rgb(const sysled_device_t *dev, sysled_rgb_t rgb);

/** @brief Read multi_intensity and scale red/green/blue back to 8-bit RGB. */
int sysled_multicolor_get_rgb(const sysled_device_t *dev, sysled_rgb_t *rgb);

/** @brief Write multi_intensity only (without touching trigger or master brightness). */
int sysled_multicolor_write_channels(const sysled_device_t *dev,
                                     const uint32_t *values, size_t count);

/** @brief Map 8-bit RGB and write multi_intensity only (no trigger/brightness write). */
int sysled_multicolor_write_rgb(const sysled_device_t *dev, sysled_rgb_t rgb);

/** @brief Set ON/OFF state for a multicolour LED while preserving stored colour. */
int sysled_multicolor_set_state(const sysled_device_t *dev, bool on);

/** @brief Query ON/OFF state for a multicolour LED (brightness > 0 && any channel > 0). */
int sysled_multicolor_get_state(const sysled_device_t *dev, bool *is_on);

/* --------------------------------------------------------------------------
 * Pattern control (src/control/pattern.c)
 * -------------------------------------------------------------------------- */

/** @brief Apply @p pattern while preserving the LED's current brightness. */
int sysled_pattern_set(const sysled_device_t *dev, sysled_pattern_t pattern);

/**
 * @brief Apply @p pattern with an optional explicit brightness override.
 *
 * When @p has_explicit_br is true, uses @p explicit_br instead of reading
 * current brightness, updating an already-active timer directly without
 * bouncing the trigger.
 */
int sysled_pattern_set_with_brightness(const sysled_device_t *dev,
                                       sysled_pattern_t pattern,
                                       bool has_explicit_br,
                                       uint32_t explicit_br);

#endif /* SYSLED_INTERNAL_H */

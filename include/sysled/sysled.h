/* SPDX-License-Identifier: MIT */
/*
 * sysled.h - Public API for SysLED, a generic Linux LED class library.
 *
 * Supports library context lifecycle, dynamic LED discovery/classification
 * under /sys/class/leds, and solo (single-channel) LED ON/OFF control.
 */

#ifndef SYSLED_H
#define SYSLED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Library status and error codes. */
typedef enum {
    SYSLED_OK               =  0,
    SYSLED_ERR_INVALID_ARG  = -1, /* NULL pointer or invalid argument */
    SYSLED_ERR_NO_MEM       = -2, /* Memory allocation failure */
    SYSLED_ERR_NOT_FOUND    = -3, /* Sysfs LED root or device not found */
    SYSLED_ERR_PERMISSION   = -4, /* Insufficient permission to access sysfs */
    SYSLED_ERR_IO           = -5, /* Filesystem or I/O error */
    SYSLED_ERR_UNSUPPORTED  = -6, /* Operation not supported for this LED type */
    SYSLED_ERR_OUT_OF_RANGE = -7, /* Brightness value exceeds max_brightness */
} sysled_err_t;

/* High-level LED classification derived from sysfs attributes. */
typedef enum {
    SYSLED_TYPE_UNKNOWN = 0, /* Missing core attributes or incomplete metadata */
    SYSLED_TYPE_SINGLE,      /* Valid single-channel LED */
    SYSLED_TYPE_RGB,         /* Valid 3-channel RGB LED (red, green, blue) */
    SYSLED_TYPE_MULTICOLOR,  /* Valid multicolour LED (other layouts, incl. >3 ch) */
} sysled_type_t;

/* Capability bitmask flags for a discovered LED device. */
typedef enum {
    SYSLED_CAP_NONE           = 0u,
    SYSLED_CAP_BRIGHTNESS     = (1u << 0), /* brightness attribute present */
    SYSLED_CAP_MAX_BRIGHTNESS = (1u << 1), /* valid max_brightness present */
    SYSLED_CAP_TRIGGER        = (1u << 2), /* trigger attribute present */
    SYSLED_CAP_MULTICOLOR     = (1u << 3), /* validated multi_index + multi_intensity */
    SYSLED_CAP_RGB            = (1u << 4), /* multicolour LED with red, green, blue */
} sysled_cap_t;

/* RGB channel intensities (0 .. max_brightness per channel). */
typedef struct {
    uint32_t r;
    uint32_t g;
    uint32_t b;
} sysled_rgb_t;

/* Metadata describing a single discovered Linux LED class device. */
typedef struct {
    char          *name;           /* Sysfs directory name (e.g. "status:green") */
    char          *path;           /* Full sysfs path to the LED directory */
    sysled_type_t  type;           /* Classification result */
    uint32_t       capabilities;   /* Bitmask of sysled_cap_t values */
    uint32_t       max_brightness; /* Parsed max_brightness (0 if unavailable) */
    char         **channels;       /* Validated channel names from multi_index */
    size_t         channel_count;  /* Number of entries in channels (0 if none) */
} sysled_device_t;

/* Dynamic list of discovered LED devices. */
typedef struct {
    sysled_device_t *items;
    size_t           count;
} sysled_list_t;

/* Opaque SysLED library context. */
typedef struct sysled_ctx sysled_ctx_t;

/* Opaque handle for an opened LED device. */
typedef struct sysled_handle sysled_t;

/**
 * sysled_init() - Initialise a SysLED library context using /sys/class/leds.
 *
 * @ctx  Output pointer receiving the allocated context on success.
 *
 * Returns SYSLED_OK on success or a negative sysled_err_t code.
 */
int sysled_init(sysled_ctx_t **ctx);

/**
 * sysled_cleanup() - Release a SysLED library context.
 *
 * Safe to call with NULL.
 */
void sysled_cleanup(sysled_ctx_t *ctx);

/**
 * sysled_discover() - Discover and classify LED devices in the Linux LED class.
 *
 * @ctx   Initialised library context.
 * @list  Output structure populated with dynamically allocated LED entries.
 *        Caller must release resources with sysled_list_free().
 *
 * Returns SYSLED_OK on success (including when 0 LEDs exist) or a negative
 * sysled_err_t code. On failure, @list is reset to empty (items=NULL, count=0).
 */
int sysled_discover(sysled_ctx_t *ctx, sysled_list_t *list);

/**
 * sysled_list_free() - Release all memory owned by a sysled_list_t.
 *
 * Safe to call with NULL or an already-freed/empty list.
 */
void sysled_list_free(sysled_list_t *list);

/**
 * sysled_open() - Open and classify a single LED device by its sysfs name.
 *
 * @ctx   Initialised library context.
 * @name  Sysfs LED directory name (e.g. "status:green").
 * @led   Output pointer receiving the allocated handle on success.
 *        Caller must release resources with sysled_close().
 *
 * Returns SYSLED_OK on success or a negative sysled_err_t code.
 */
int sysled_open(sysled_ctx_t *ctx, const char *name, sysled_t **led);

/**
 * sysled_close() - Release an opened LED handle without modifying LED state.
 *
 * Safe to call with NULL.
 */
void sysled_close(sysled_t *led);

/**
 * sysled_get_info() - Return read-only metadata for an opened LED handle.
 *
 * Returns NULL if @led is NULL. The returned pointer remains valid until
 * sysled_close(@led) is called.
 */
const sysled_device_t *sysled_get_info(const sysled_t *led);

/**
 * sysled_on() - Turn an LED ON (supports solo and multicolour LEDs).
 *
 * Resets trigger to "none" when a trigger attribute is present, then sets
 * brightness to max_brightness (or 1 if max_brightness is unavailable).
 * For multicolour LEDs, existing multi_intensity values are preserved when
 * non-zero; if all channels are 0, all channels are set to max_brightness.
 * Returns SYSLED_ERR_UNSUPPORTED for incomplete/unknown LED devices.
 */
int sysled_on(sysled_t *led);

/**
 * sysled_off() - Turn an LED OFF (supports solo and multicolour LEDs).
 *
 * Resets trigger to "none" when a trigger attribute is present and sets
 * brightness to 0. For multicolour LEDs, existing multi_intensity values are
 * preserved so a subsequent sysled_on() restores the previous colour.
 * Returns SYSLED_ERR_UNSUPPORTED for incomplete/unknown LED devices.
 */
int sysled_off(sysled_t *led);

/**
 * sysled_set_state() - Turn an LED ON or OFF (supports solo and multicolour).
 */
int sysled_set_state(sysled_t *led, bool on);

/**
 * sysled_get_state() - Read whether an LED is currently ON.
 *
 * For solo LEDs: true if brightness > 0.
 * For multicolour LEDs: true if brightness > 0 and at least one channel > 0.
 * Returns SYSLED_ERR_UNSUPPORTED for incomplete/unknown LED devices.
 */
int sysled_get_state(const sysled_t *led, bool *is_on);

/**
 * sysled_set_brightness() - Set raw LED brightness (0 .. max_brightness).
 *
 * Works on any LED exposing a brightness attribute (single-channel or
 * multicolour master brightness). Resets trigger to "none" when present.
 * Returns SYSLED_ERR_OUT_OF_RANGE if @value exceeds max_brightness.
 */
int sysled_set_brightness(sysled_t *led, uint32_t value);

/**
 * sysled_get_brightness() - Read current raw LED brightness from sysfs.
 */
int sysled_get_brightness(const sysled_t *led, uint32_t *value);

/**
 * sysled_set_brightness_percent() - Set LED brightness as a percentage (0..100).
 *
 * Scales linearly to 0 .. max_brightness with integer rounding.
 * Returns SYSLED_ERR_INVALID_ARG if @percent > 100.
 */
int sysled_set_brightness_percent(sysled_t *led, uint8_t percent);

/**
 * sysled_get_brightness_percent() - Read current LED brightness as 0..100%.
 */
int sysled_get_brightness_percent(const sysled_t *led, uint8_t *percent);

/**
 * sysled_set_channels() - Set raw channel intensities for a multicolour LED.
 *
 * @led     Opened LED handle with SYSLED_CAP_MULTICOLOR.
 * @values  Array of channel intensities in multi_index order (0..max_brightness).
 * @count   Number of elements in @values (must equal info->channel_count).
 *
 * Resets trigger to "none" when present, writes multi_intensity, and updates
 * master brightness (max_brightness if any channel > 0, else 0).
 */
int sysled_set_channels(sysled_t *led, const uint32_t *values, size_t count);

/**
 * sysled_get_channels() - Read current channel intensities for a multicolour LED.
 *
 * @led     Opened LED handle with SYSLED_CAP_MULTICOLOR.
 * @values  Output buffer receiving intensities in multi_index order.
 * @count   Number of elements in @values (must equal info->channel_count).
 */
int sysled_get_channels(const sysled_t *led, uint32_t *values, size_t count);

/**
 * sysled_set_rgb() - Set RGB channel intensities on an RGB-capable LED.
 *
 * Maps r, g, b using the channel positions discovered from multi_index (works
 * regardless of channel order). On >3-channel RGB-capable LEDs (e.g. RGBW),
 * non-RGB channels are set to 0.
 */
int sysled_set_rgb(sysled_t *led, sysled_rgb_t rgb);

/**
 * sysled_get_rgb() - Read RGB channel intensities from an RGB-capable LED.
 */
int sysled_get_rgb(const sysled_t *led, sysled_rgb_t *rgb);

/**
 * sysled_strerror() - Return a static human-readable string for an error code.
 */
const char *sysled_strerror(int err);

/**
 * sysled_type_name() - Return a static human-readable name for a sysled_type_t.
 */
const char *sysled_type_name(sysled_type_t type);

#ifdef __cplusplus
}
#endif

#endif /* SYSLED_H */

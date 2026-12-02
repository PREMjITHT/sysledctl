/* SPDX-License-Identifier: MIT */
/*
 * sysled.h - Public API for SysLED, a generic Linux LED class library.
 *
 * Supports dynamic LED discovery/classification under /sys/class/leds,
 * uniform ON/OFF state control, raw/percentage brightness, generic N-channel
 * multicolour control, hardware-independent 8-bit RGB colours, kernel-backed
 * patterns, and combined multi-option apply.
 */

#ifndef SYSLED_H
#define SYSLED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__GNUC__) && __GNUC__ >= 4
#define SYSLED_API __attribute__((visibility("default")))
#else
#define SYSLED_API
#endif

#define SYSLED_VERSION_MAJOR 0
#define SYSLED_VERSION_MINOR 1
#define SYSLED_VERSION_PATCH 0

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
    SYSLED_ERR_OUT_OF_RANGE = -7, /* Raw value exceeds device max_brightness */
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

/*
 * Standard 8-bit RGB colour (0..255 per channel).
 * Automatically scaled to/from each device's max_brightness by sysled_set_rgb()
 * and sysled_get_rgb().
 */
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} sysled_rgb_t;

/* Predefined RGB colours (pass directly to sysled_set_rgb()). */
#define SYSLED_COLOR_OFF     ((sysled_rgb_t){   0u,   0u,   0u })
#define SYSLED_COLOR_RED     ((sysled_rgb_t){ 255u,   0u,   0u })
#define SYSLED_COLOR_GREEN   ((sysled_rgb_t){   0u, 255u,   0u })
#define SYSLED_COLOR_BLUE    ((sysled_rgb_t){   0u,   0u, 255u })
#define SYSLED_COLOR_YELLOW  ((sysled_rgb_t){ 255u, 255u,   0u })
#define SYSLED_COLOR_CYAN    ((sysled_rgb_t){   0u, 255u, 255u })
#define SYSLED_COLOR_MAGENTA ((sysled_rgb_t){ 255u,   0u, 255u })
#define SYSLED_COLOR_WHITE   ((sysled_rgb_t){ 255u, 255u, 255u })
#define SYSLED_COLOR_ORANGE  ((sysled_rgb_t){ 255u, 128u,   0u })
#define SYSLED_COLOR_AMBER   ((sysled_rgb_t){ 255u, 191u,   0u })
#define SYSLED_COLOR_PURPLE  ((sysled_rgb_t){ 128u,   0u, 255u })

/* Entry in the predefined named-colour table. */
typedef struct {
    const char  *name;
    sysled_rgb_t rgb;
} sysled_named_color_t;

/* Pattern execution modes backed by Linux LED class triggers. */
typedef enum {
    SYSLED_PATTERN_OFF = 0,     /* Steady OFF (trigger="none", brightness=0) */
    SYSLED_PATTERN_SOLID,       /* Steady ON (trigger="none") */
    SYSLED_PATTERN_TIMER,       /* Kernel "timer" trigger (delay_on_ms / delay_off_ms) */
    SYSLED_PATTERN_HEARTBEAT,   /* Kernel "heartbeat" trigger (when available) */
} sysled_pattern_mode_t;

/* LED pattern definition (used for both predefined and custom blink patterns). */
typedef struct {
    sysled_pattern_mode_t mode;
    uint32_t              delay_on_ms;  /* ON duration in ms (for TIMER mode) */
    uint32_t              delay_off_ms; /* OFF duration in ms (for TIMER mode) */
} sysled_pattern_t;

/* Predefined and custom patterns (pass directly to sysled_set_pattern()). */
#define SYSLED_PAT_OFF             ((sysled_pattern_t){ SYSLED_PATTERN_OFF,         0u,    0u })
#define SYSLED_PAT_SOLID           ((sysled_pattern_t){ SYSLED_PATTERN_SOLID,       0u,    0u })
#define SYSLED_PAT_TOGGLE          ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,     500u,  500u })
#define SYSLED_PAT_SLOW_BLINK      ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,    1000u, 1000u })
#define SYSLED_PAT_FAST_BLINK      ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,     150u,  150u })
#define SYSLED_PAT_PULSE           ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,     100u,  900u })
#define SYSLED_PAT_HEARTBEAT       ((sysled_pattern_t){ SYSLED_PATTERN_HEARTBEAT,   0u,    0u })
#define SYSLED_PAT_CUSTOM(on, off) ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,    (on),  (off) })

/* Entry in the predefined named-pattern table. */
typedef struct {
    const char      *name;
    sysled_pattern_t pattern;
} sysled_named_pattern_t;

/*
 * Combined LED configuration applied in hardware-safe order by sysled_apply().
 * Set the corresponding has_* flag for each field you want to apply.
 */
typedef struct {
    bool             has_state;
    bool             state;              /* true = ON, false = OFF */

    bool             has_brightness;
    uint32_t         brightness;         /* Raw 0..max_brightness */

    bool             has_brightness_pct;
    uint8_t          brightness_pct;     /* Percentage 0..100 */

    bool             has_rgb;
    sysled_rgb_t     rgb;                /* 8-bit RGB 0..255 (auto-scaled) */

    bool             has_channels;
    const uint32_t  *channels;           /* Raw N-channel intensities */
    size_t           channel_count;

    bool             has_pattern;
    sysled_pattern_t pattern;            /* Predefined or custom pattern */
} sysled_config_t;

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

/* Opaque SysLED library context and opened LED device handle. */
typedef struct sysled_ctx sysled_ctx_t;
typedef struct sysled_handle sysled_t;

/* Context lifecycle & discovery */
SYSLED_API int  sysled_init(sysled_ctx_t **ctx);
SYSLED_API void sysled_cleanup(sysled_ctx_t *ctx);

SYSLED_API int  sysled_discover(sysled_ctx_t *ctx, sysled_list_t *list);
SYSLED_API void sysled_list_free(sysled_list_t *list);

/* Device handle lifecycle */
SYSLED_API int  sysled_open(sysled_ctx_t *ctx, const char *name, sysled_t **led);
SYSLED_API void sysled_close(sysled_t *led);
SYSLED_API const sysled_device_t *sysled_get_info(const sysled_t *led);

/*
 * Uniform ON/OFF state control (supports both single-channel and multicolour).
 * For multicolour LEDs: OFF preserves multi_intensity so a subsequent ON
 * restores the previous colour; ON from all-zero channels lights all channels.
 */
SYSLED_API int sysled_set_state(sysled_t *led, bool on);
SYSLED_API int sysled_get_state(const sysled_t *led, bool *is_on);

static inline int sysled_on(sysled_t *led)
{
    return sysled_set_state(led, true);
}

static inline int sysled_off(sysled_t *led)
{
    return sysled_set_state(led, false);
}

/* Brightness control: raw (0..max_brightness) and percentage (0..100). */
SYSLED_API int sysled_set_brightness(sysled_t *led, uint32_t value);
SYSLED_API int sysled_get_brightness(const sysled_t *led, uint32_t *value);
SYSLED_API int sysled_set_brightness_percent(sysled_t *led, uint8_t percent);
SYSLED_API int sysled_get_brightness_percent(const sysled_t *led, uint8_t *percent);

/* Raw N-channel multicolour control (0..max_brightness in multi_index order). */
SYSLED_API int sysled_set_channels(sysled_t *led, const uint32_t *values, size_t count);
SYSLED_API int sysled_get_channels(const sysled_t *led, uint32_t *values, size_t count);

/*
 * RGB colour control (0..255 per channel, auto-scaled to max_brightness).
 * Accepts both custom sysled_rgb_t values and SYSLED_COLOR_* constants.
 * Maps channels dynamically from multi_index; zeroes extra channels on RGBW.
 */
SYSLED_API int sysled_set_rgb(sysled_t *led, sysled_rgb_t rgb);
SYSLED_API int sysled_get_rgb(const sysled_t *led, sysled_rgb_t *rgb);

/* Predefined named-colour lookup (case-insensitive) and enumeration. */
SYSLED_API int sysled_rgb_from_name(const char *name, sysled_rgb_t *rgb);
SYSLED_API const sysled_named_color_t *sysled_named_colors(size_t *count);

/*
 * Pattern control (works on both single-channel and multicolour LEDs).
 * Accepts both predefined SYSLED_PAT_* constants and SYSLED_PAT_CUSTOM(on, off).
 * Preserves existing brightness (>0) and multicolour channel values (non-zero).
 */
SYSLED_API int sysled_set_pattern(sysled_t *led, sysled_pattern_t pattern);

/* Predefined named-pattern lookup (case-insensitive) and enumeration. */
SYSLED_API int sysled_pattern_from_name(const char *name, sysled_pattern_t *pattern);
SYSLED_API const sysled_named_pattern_t *sysled_named_patterns(size_t *count);

/*
 * Apply one or more settings (colour/channels, brightness, pattern, state)
 * in hardware-safe order. Validates all requested fields before writing sysfs.
 */
SYSLED_API int sysled_apply(sysled_t *led, const sysled_config_t *cfg);

/* Diagnostic & version helpers */
SYSLED_API const char *sysled_strerror(int err);
SYSLED_API const char *sysled_type_name(sysled_type_t type);
SYSLED_API const char *sysled_version(void);

#ifdef __cplusplus
}
#endif

#endif /* SYSLED_H */

/* SPDX-License-Identifier: MIT */
/**
 * @file sysled.h
 * @brief Public C11 API for libsysled, a generic Linux LED class library.
 *
 * libsysled provides a hardware-independent interface over `/sys/class/leds`:
 * - Dynamic LED discovery and classification (single-channel, RGB, multicolour).
 * - Uniform ON/OFF state control and raw/percentage brightness control.
 * - Generic N-channel multicolour and auto-scaled 8-bit RGB colour control.
 * - Kernel-backed blink and heartbeat patterns (`timer` and `heartbeat` triggers).
 * - Atomic-style multi-option updates via sysled_apply().
 */

#ifndef SYSLED_H
#define SYSLED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief Symbol export attribute for the public shared library ABI. */
#if defined(__GNUC__) && __GNUC__ >= 4
#define SYSLED_API __attribute__((visibility("default")))
#else
#define SYSLED_API
#endif

/** @name Library Version Macros
 *  Compile-time semantic version components. Use sysled_version() to query
 *  the linked runtime version string.
 *  @{
 */
#define SYSLED_VERSION_MAJOR 0 /**< Major version number. */
#define SYSLED_VERSION_MINOR 1 /**< Minor version number. */
#define SYSLED_VERSION_PATCH 0 /**< Patch version number. */
/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup sysled_types Types, Constants, and Error Codes
 * @brief Core enums, structs, predefined colours, and predefined patterns.
 * @{
 */

/** @brief Status and error codes returned by SysLED functions. */
typedef enum {
    SYSLED_OK               =  0, /**< Operation succeeded. */
    SYSLED_ERR_INVALID_ARG  = -1, /**< NULL pointer, empty string, or invalid parameter. */
    SYSLED_ERR_NO_MEM       = -2, /**< Heap memory allocation failed. */
    SYSLED_ERR_NOT_FOUND    = -3, /**< Sysfs LED root directory or LED device not found. */
    SYSLED_ERR_PERMISSION   = -4, /**< Insufficient filesystem permission to access sysfs. */
    SYSLED_ERR_IO           = -5, /**< Sysfs read/write failure or malformed attribute value. */
    SYSLED_ERR_UNSUPPORTED  = -6, /**< Operation or trigger not supported by this LED. */
    SYSLED_ERR_OUT_OF_RANGE = -7, /**< Raw value exceeds the device's `max_brightness`. */
} sysled_err_t;

/** @brief High-level LED classification derived from sysfs attributes. */
typedef enum {
    SYSLED_TYPE_UNKNOWN = 0, /**< Missing core attributes or inconsistent metadata. */
    SYSLED_TYPE_SINGLE,      /**< Single-channel LED (`brightness` without multicolour). */
    SYSLED_TYPE_RGB,         /**< 3-channel RGB LED (`red`, `green`, `blue` in any order). */
    SYSLED_TYPE_MULTICOLOR,  /**< Multicolour LED with non-RGB or >3 channel layouts (e.g. RGBW). */
} sysled_type_t;

/** @brief Bitmask flags describing capabilities detected for an LED device. */
typedef enum {
    SYSLED_CAP_NONE           = 0u,        /**< No capabilities detected. */
    SYSLED_CAP_BRIGHTNESS     = (1u << 0), /**< `brightness` sysfs attribute present. */
    SYSLED_CAP_MAX_BRIGHTNESS = (1u << 1), /**< Valid positive `max_brightness` present. */
    SYSLED_CAP_TRIGGER        = (1u << 2), /**< `trigger` sysfs attribute present. */
    SYSLED_CAP_MULTICOLOR     = (1u << 3), /**< Validated `multi_index` and `multi_intensity`. */
    SYSLED_CAP_RGB            = (1u << 4), /**< Multicolour LED containing `red`, `green`, `blue`. */
} sysled_cap_t;

/**
 * @brief Hardware-independent 8-bit RGB colour (0..255 per channel).
 *
 * Automatically scaled to and from each device's `max_brightness` by
 * sysled_set_rgb() and sysled_get_rgb().
 */
typedef struct {
    uint8_t r; /**< Red channel intensity (0..255). */
    uint8_t g; /**< Green channel intensity (0..255). */
    uint8_t b; /**< Blue channel intensity (0..255). */
} sysled_rgb_t;

/** @name Predefined RGB Colours
 *  Pass directly to sysled_set_rgb() or assign to sysled_config_t::rgb.
 *  @{
 */
#define SYSLED_COLOR_OFF     ((sysled_rgb_t){   0u,   0u,   0u }) /**< All channels off. */
#define SYSLED_COLOR_RED     ((sysled_rgb_t){ 255u,   0u,   0u }) /**< Pure red. */
#define SYSLED_COLOR_GREEN   ((sysled_rgb_t){   0u, 255u,   0u }) /**< Pure green. */
#define SYSLED_COLOR_BLUE    ((sysled_rgb_t){   0u,   0u, 255u }) /**< Pure blue. */
#define SYSLED_COLOR_YELLOW  ((sysled_rgb_t){ 255u, 255u,   0u }) /**< Yellow. */
#define SYSLED_COLOR_CYAN    ((sysled_rgb_t){   0u, 255u, 255u }) /**< Cyan. */
#define SYSLED_COLOR_MAGENTA ((sysled_rgb_t){ 255u,   0u, 255u }) /**< Magenta. */
#define SYSLED_COLOR_WHITE   ((sysled_rgb_t){ 255u, 255u, 255u }) /**< White. */
#define SYSLED_COLOR_ORANGE  ((sysled_rgb_t){ 255u, 128u,   0u }) /**< Orange. */
#define SYSLED_COLOR_AMBER   ((sysled_rgb_t){ 255u, 191u,   0u }) /**< Amber. */
#define SYSLED_COLOR_PURPLE  ((sysled_rgb_t){ 128u,   0u, 255u }) /**< Purple. */
/** @} */

/** @brief Entry in the built-in named-colour lookup table. */
typedef struct {
    const char  *name; /**< Canonical lowercase colour name (e.g. `"amber"`). */
    sysled_rgb_t rgb;  /**< Corresponding 8-bit RGB value. */
} sysled_named_color_t;

/** @brief Pattern execution modes backed by Linux LED class triggers. */
typedef enum {
    SYSLED_PATTERN_OFF = 0,     /**< Steady OFF (`trigger="none"`, `brightness=0`). */
    SYSLED_PATTERN_SOLID,       /**< Steady ON (`trigger="none"`). */
    SYSLED_PATTERN_TIMER,       /**< Kernel `timer` trigger using `delay_on` / `delay_off`. */
    SYSLED_PATTERN_HEARTBEAT,   /**< Kernel `heartbeat` trigger (when supported by kernel). */
} sysled_pattern_mode_t;

/** @brief LED pattern specification for predefined and custom blink timings. */
typedef struct {
    sysled_pattern_mode_t mode;         /**< Execution mode. */
    uint32_t              delay_on_ms;  /**< ON duration in milliseconds (TIMER mode, > 0). */
    uint32_t              delay_off_ms; /**< OFF duration in milliseconds (TIMER mode, > 0). */
} sysled_pattern_t;

/** @name Predefined and Custom Patterns
 *  Pass directly to sysled_set_pattern() or assign to sysled_config_t::pattern.
 *  @{
 */
#define SYSLED_PAT_OFF             ((sysled_pattern_t){ SYSLED_PATTERN_OFF,         0u,    0u }) /**< Steady off. */
#define SYSLED_PAT_SOLID           ((sysled_pattern_t){ SYSLED_PATTERN_SOLID,       0u,    0u }) /**< Steady on. */
#define SYSLED_PAT_TOGGLE          ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,     500u,  500u }) /**< 1 Hz blink (500ms on / 500ms off). */
#define SYSLED_PAT_SLOW_BLINK      ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,    1000u, 1000u }) /**< 0.5 Hz blink (1000ms on / 1000ms off). */
#define SYSLED_PAT_FAST_BLINK      ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,     150u,  150u }) /**< Fast blink (150ms on / 150ms off). */
#define SYSLED_PAT_PULSE           ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,     100u,  900u }) /**< Short pulse (100ms on / 900ms off). */
#define SYSLED_PAT_HEARTBEAT       ((sysled_pattern_t){ SYSLED_PATTERN_HEARTBEAT,   0u,    0u }) /**< Kernel heartbeat trigger. */
#define SYSLED_PAT_CUSTOM(on, off) ((sysled_pattern_t){ SYSLED_PATTERN_TIMER,    (on),  (off) }) /**< Custom timer blink (ms on / ms off). */
/** @} */

/** @brief Entry in the built-in named-pattern lookup table. */
typedef struct {
    const char      *name;    /**< Canonical lowercase pattern name (e.g. `"pulse"`). */
    sysled_pattern_t pattern; /**< Corresponding pattern definition. */
} sysled_named_pattern_t;

/**
 * @brief Combined LED configuration applied in hardware-safe order by sysled_apply().
 *
 * Zero-initialize this structure and set the corresponding `has_*` flag for
 * each setting to apply. Mutually exclusive pairs (`has_brightness` vs
 * `has_brightness_pct`, `has_rgb` vs `has_channels`, `has_state` vs
 * `has_pattern`) are rejected with ::SYSLED_ERR_INVALID_ARG.
 */
typedef struct {
    bool             has_state;          /**< Apply @ref state. */
    bool             state;              /**< Desired ON (`true`) or OFF (`false`) state. */

    bool             has_brightness;     /**< Apply raw @ref brightness. */
    uint32_t         brightness;         /**< Raw brightness (`0..max_brightness`). */

    bool             has_brightness_pct; /**< Apply percentage @ref brightness_pct. */
    uint8_t          brightness_pct;     /**< Percentage brightness (`0..100`). */

    bool             has_rgb;            /**< Apply 8-bit @ref rgb colour. */
    sysled_rgb_t     rgb;                /**< 8-bit RGB colour (auto-scaled to hardware). */

    bool             has_channels;       /**< Apply raw @ref channels array. */
    const uint32_t  *channels;           /**< Raw per-channel intensities (`0..max_brightness`). */
    size_t           channel_count;      /**< Number of elements in @ref channels. */

    bool             has_pattern;        /**< Apply @ref pattern. */
    sysled_pattern_t pattern;            /**< Predefined or custom blink/heartbeat pattern. */
} sysled_config_t;

/** @brief Metadata describing a single discovered Linux LED class device. */
typedef struct {
    char          *name;           /**< Sysfs directory name (e.g. `"status:green"`). */
    char          *path;           /**< Full sysfs path to the LED directory. */
    sysled_type_t  type;           /**< High-level classification result. */
    uint32_t       capabilities;   /**< Bitmask of ::sysled_cap_t flags. */
    uint32_t       max_brightness; /**< Parsed `max_brightness` (`0` if unavailable). */
    char         **channels;       /**< Validated channel names from `multi_index`. */
    size_t         channel_count;  /**< Number of entries in @ref channels (`0` if none). */
} sysled_device_t;

/** @brief Dynamic array of discovered LED devices owned by the caller. */
typedef struct {
    sysled_device_t *items; /**< Array of @ref count discovered LED entries. */
    size_t           count; /**< Number of discovered LEDs. */
} sysled_list_t;

/** @brief Opaque SysLED library context handle. */
typedef struct sysled_ctx sysled_ctx_t;

/** @brief Opaque handle to an opened LED device. */
typedef struct sysled_handle sysled_t;

/** @} */ /* end of sysled_types */

/**
 * @defgroup sysled_lifecycle Context, Discovery, and Device Lifecycle
 * @brief Creating contexts, discovering LEDs, and opening device handles.
 * @{
 */

/**
 * @brief Initialize a new SysLED library context.
 *
 * @param[out] ctx Receives the newly allocated context pointer on success
 *                 (set to `NULL` on failure).
 * @return ::SYSLED_OK on success, ::SYSLED_ERR_INVALID_ARG if @p ctx is `NULL`,
 *         or ::SYSLED_ERR_NO_MEM on allocation failure.
 */
SYSLED_API int sysled_init(sysled_ctx_t **ctx);

/**
 * @brief Release a SysLED context created by sysled_init().
 *
 * @param[in] ctx Context to free (`NULL` is a safe no-op).
 */
SYSLED_API void sysled_cleanup(sysled_ctx_t *ctx);

/**
 * @brief Discover and classify all LED devices under the sysfs LED root.
 *
 * Populates @p list with metadata sorted deterministically by LED name.
 * The caller must release the list with sysled_list_free().
 *
 * @param[in]  ctx  Initialized library context.
 * @param[out] list Output list populated on success (zeroed on failure).
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_discover(sysled_ctx_t *ctx, sysled_list_t *list);

/**
 * @brief Free all memory held by a ::sysled_list_t from sysled_discover().
 *
 * @param[in,out] list List to release (`NULL` is a safe no-op).
 */
SYSLED_API void sysled_list_free(sysled_list_t *list);

/**
 * @brief Open and classify a specific LED device by its sysfs directory name.
 *
 * Rejects path-traversal names (`"."`, `".."`, or names containing `'/'`).
 * Close the returned handle with sysled_close().
 *
 * @param[in]  ctx  Initialized library context.
 * @param[in]  name Sysfs LED name (e.g. `"rgb:indicator"`).
 * @param[out] led  Receives the opened LED handle on success.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_open(sysled_ctx_t *ctx, const char *name, sysled_t **led);

/**
 * @brief Close an LED handle opened by sysled_open().
 *
 * @param[in] led Handle to close (`NULL` is a safe no-op).
 */
SYSLED_API void sysled_close(sysled_t *led);

/**
 * @brief Return read-only device metadata for an opened LED handle.
 *
 * The returned pointer remains valid until sysled_close() is called on @p led.
 *
 * @param[in] led Opened LED handle.
 * @return Pointer to device metadata, or `NULL` if @p led is `NULL`.
 */
SYSLED_API const sysled_device_t *sysled_get_info(const sysled_t *led);

/** @} */ /* end of sysled_lifecycle */

/**
 * @defgroup sysled_state State and Brightness Control
 * @brief Uniform ON/OFF switching and raw/percentage brightness control.
 * @{
 */

/**
 * @brief Turn an LED ON or OFF (supports both single-channel and multicolour).
 *
 * Resets any active kernel trigger to `"none"`. For multicolour LEDs, turning
 * OFF sets master `brightness=0` while preserving `multi_intensity` so a
 * subsequent ON restores the previous colour; turning ON when all channels are
 * zero lights all channels at `max_brightness`.
 *
 * @param[in] led Opened LED handle.
 * @param[in] on  `true` to turn ON, `false` to turn OFF.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_set_state(sysled_t *led, bool on);

/**
 * @brief Query whether an LED is currently ON or OFF.
 *
 * A single-channel LED is ON when `brightness > 0`. A multicolour LED is ON
 * when `brightness > 0` and at least one channel in `multi_intensity` is > 0.
 *
 * @param[in]  led   Opened LED handle.
 * @param[out] is_on Receives `true` if ON, `false` if OFF.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_get_state(const sysled_t *led, bool *is_on);

/**
 * @brief Convenience wrapper to turn an LED ON (`sysled_set_state(led, true)`).
 * @param[in] led Opened LED handle.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
static inline int sysled_on(sysled_t *led)
{
    return sysled_set_state(led, true);
}

/**
 * @brief Convenience wrapper to turn an LED OFF (`sysled_set_state(led, false)`).
 * @param[in] led Opened LED handle.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
static inline int sysled_off(sysled_t *led)
{
    return sysled_set_state(led, false);
}

/**
 * @brief Set raw LED brightness (`0..max_brightness`).
 *
 * Resets any active kernel trigger to `"none"` before writing `brightness`.
 *
 * @param[in] led   Opened LED handle.
 * @param[in] value Raw brightness value (`<= max_brightness`).
 * @return ::SYSLED_OK on success, ::SYSLED_ERR_OUT_OF_RANGE if @p value exceeds
 *         `max_brightness`, or another negative ::sysled_err_t code.
 */
SYSLED_API int sysled_set_brightness(sysled_t *led, uint32_t value);

/**
 * @brief Read current raw LED brightness from sysfs.
 *
 * @param[in]  led   Opened LED handle.
 * @param[out] value Receives the current raw brightness value.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_get_brightness(const sysled_t *led, uint32_t *value);

/**
 * @brief Set LED brightness as a percentage (`0..100`), rounded to nearest raw step.
 *
 * @param[in] led     Opened LED handle.
 * @param[in] percent Brightness percentage (`0..100`).
 * @return ::SYSLED_OK on success, ::SYSLED_ERR_INVALID_ARG if @p percent > 100,
 *         or another negative ::sysled_err_t code.
 */
SYSLED_API int sysled_set_brightness_percent(sysled_t *led, uint8_t percent);

/**
 * @brief Read current LED brightness as a rounded percentage (`0..100`).
 *
 * @param[in]  led     Opened LED handle.
 * @param[out] percent Receives the brightness percentage (`0..100`).
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_get_brightness_percent(const sysled_t *led, uint8_t *percent);

/** @} */ /* end of sysled_state */

/**
 * @defgroup sysled_color Multicolour and RGB Control
 * @brief Generic N-channel intensities, auto-scaled 8-bit RGB, and named colours.
 * @{
 */

/**
 * @brief Set raw per-channel intensities in `multi_index` order.
 *
 * Writes `trigger="none"` (if supported), updates `multi_intensity` before
 * master `brightness` to prevent colour flicker, and sets master `brightness`
 * to `max_brightness` (if any channel is non-zero) or `0` (if all channels are 0).
 *
 * @param[in] led    Opened multicolour LED handle.
 * @param[in] values Array of @p count channel intensities (`0..max_brightness`).
 * @param[in] count  Must match `sysled_get_info(led)->channel_count`.
 * @return ::SYSLED_OK on success, ::SYSLED_ERR_UNSUPPORTED for non-multicolour LEDs,
 *         ::SYSLED_ERR_OUT_OF_RANGE if any channel exceeds `max_brightness`, or
 *         another negative ::sysled_err_t code.
 */
SYSLED_API int sysled_set_channels(sysled_t *led, const uint32_t *values, size_t count);

/**
 * @brief Read current raw per-channel intensities in `multi_index` order.
 *
 * @param[in]  led    Opened multicolour LED handle.
 * @param[out] values Output buffer of at least @p count elements.
 * @param[in]  count  Must match `sysled_get_info(led)->channel_count`.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_get_channels(const sysled_t *led, uint32_t *values, size_t count);

/**
 * @brief Set an RGB colour (0..255 per channel), auto-scaled to hardware range.
 *
 * Maps `red`, `green`, and `blue` dynamically using the device's `multi_index`.
 * On LEDs with extra channels (e.g. RGBW), non-RGB channels are set to `0`.
 *
 * @param[in] led Opened RGB-capable LED handle (::SYSLED_CAP_RGB).
 * @param[in] rgb 8-bit RGB colour (custom or `SYSLED_COLOR_*` macro).
 * @return ::SYSLED_OK on success, ::SYSLED_ERR_UNSUPPORTED if LED lacks RGB channels,
 *         or another negative ::sysled_err_t code.
 */
SYSLED_API int sysled_set_rgb(sysled_t *led, sysled_rgb_t rgb);

/**
 * @brief Read the current RGB colour, scaled back to 8-bit (`0..255`) values.
 *
 * @param[in]  led Opened RGB-capable LED handle.
 * @param[out] rgb Receives the scaled 8-bit RGB colour.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_get_rgb(const sysled_t *led, sysled_rgb_t *rgb);

/**
 * @brief Resolve a predefined colour name (case-insensitive) to an RGB value.
 *
 * @param[in]  name Colour name (e.g. `"red"`, `"Amber"`).
 * @param[out] rgb  Receives the matching ::sysled_rgb_t on success.
 * @return ::SYSLED_OK on success, or ::SYSLED_ERR_INVALID_ARG if unknown/invalid.
 */
SYSLED_API int sysled_rgb_from_name(const char *name, sysled_rgb_t *rgb);

/**
 * @brief Return the static table of built-in named RGB colours.
 *
 * @param[out] count Optional pointer receiving the number of entries (may be `NULL`).
 * @return Pointer to a static read-only array of ::sysled_named_color_t.
 */
SYSLED_API const sysled_named_color_t *sysled_named_colors(size_t *count);

/** @} */ /* end of sysled_color */

/**
 * @defgroup sysled_pattern Patterns and Combined Configuration
 * @brief Kernel-backed blink/heartbeat patterns and multi-option apply.
 * @{
 */

/**
 * @brief Apply a predefined or custom pattern to an LED.
 *
 * Works on both single-channel and multicolour LEDs. Preserves current
 * brightness (when > 0) and non-zero multicolour channels; falls back to
 * `max_brightness` if the LED was previously off.
 *
 * @param[in] led     Opened LED handle.
 * @param[in] pattern Predefined (`SYSLED_PAT_*`) or custom (`SYSLED_PAT_CUSTOM`) pattern.
 * @return ::SYSLED_OK on success, ::SYSLED_ERR_UNSUPPORTED if the required kernel
 *         trigger (`timer` or `heartbeat`) is unavailable, or another error code.
 */
SYSLED_API int sysled_set_pattern(sysled_t *led, sysled_pattern_t pattern);

/**
 * @brief Resolve a predefined pattern name (case-insensitive) to a pattern struct.
 *
 * @param[in]  name    Pattern name (e.g. `"heartbeat"`, `"slow-blink"`, `"pulse"`).
 * @param[out] pattern Receives the matching ::sysled_pattern_t on success.
 * @return ::SYSLED_OK on success, or ::SYSLED_ERR_INVALID_ARG if unknown/invalid.
 */
SYSLED_API int sysled_pattern_from_name(const char *name, sysled_pattern_t *pattern);

/**
 * @brief Return the static table of built-in named patterns.
 *
 * @param[out] count Optional pointer receiving the number of entries (may be `NULL`).
 * @return Pointer to a static read-only array of ::sysled_named_pattern_t.
 */
SYSLED_API const sysled_named_pattern_t *sysled_named_patterns(size_t *count);

/**
 * @brief Apply a combined set of LED options in hardware-safe order.
 *
 * Validates all requested fields before mutating any sysfs attribute.
 * Handles hardware-specific interactions automatically:
 * - Writes colour channels before master brightness/trigger to avoid flicker.
 * - Re-arms active `timer` triggers cleanly when brightness changes.
 * - Scales `multi_intensity` for `heartbeat` + brightness on multicolour LEDs
 *   (since Linux `ledtrig-heartbeat` drives master `brightness` to `max_brightness`).
 * - Turns the LED off cleanly when zero brightness (`0` or `0%`) is paired with a pattern.
 *
 * @param[in] led Opened LED handle.
 * @param[in] cfg Configuration struct with at least one `has_*` flag set.
 * @return ::SYSLED_OK on success, or a negative ::sysled_err_t code.
 */
SYSLED_API int sysled_apply(sysled_t *led, const sysled_config_t *cfg);

/** @} */ /* end of sysled_pattern */

/**
 * @defgroup sysled_diag Diagnostics and Version
 * @brief Human-readable strings for errors, LED types, and library version.
 * @{
 */

/**
 * @brief Convert a ::sysled_err_t error code into a human-readable message.
 * @param[in] err Error code returned by a SysLED API function.
 * @return Static null-terminated description string (never `NULL`).
 */
SYSLED_API const char *sysled_strerror(int err);

/**
 * @brief Convert a ::sysled_type_t enum value into a lowercase type name.
 * @param[in] type LED classification enum value.
 * @return Static string (`"single"`, `"rgb"`, `"multicolor"`, or `"unknown"`).
 */
SYSLED_API const char *sysled_type_name(sysled_type_t type);

/**
 * @brief Return the linked runtime library version string (e.g. `"0.1.0"`).
 * @return Static null-terminated semantic version string.
 */
SYSLED_API const char *sysled_version(void);

/** @} */ /* end of sysled_diag */

#ifdef __cplusplus
}
#endif

#endif /* SYSLED_H */

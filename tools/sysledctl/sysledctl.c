/* SPDX-License-Identifier: MIT */
/*
 * sysledctl.c - Simple CLI tool built on libsysled.
 */

#include "sysled/sysled.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(FILE *out, const char *prog)
{
    fprintf(out,
            "Usage:\n"
            "  %s -l, list                                         # List available LEDs\n"
            "  %s -c, colors                                       # List predefined colours\n"
            "  %s -p, patterns                                     # List predefined patterns\n"
            "  %s <led> on [-b <value|%%>]                          # Turn LED on\n"
            "  %s <led> off                                        # Turn LED off\n"
            "  %s <led> -s, status                                 # Show LED status\n"
            "  %s <led> -b, brightness [<value|%%>]                 # Get or set brightness\n"
            "  %s <led> -r, rgb [<r g b | name>] [-b <value|%%>]    # Get or set RGB (0-255)\n"
            "  %s <led> -c, color <name> [-b <value|%%>]            # Set predefined colour\n"
            "  %s <led> -C, channels [<v1 v2 ...>]                 # Get or set raw channels\n"
            "  %s <led> -p, pattern <name | on_ms off_ms>          # Set predefined/custom pattern\n"
            "\n"
            "Options can be combined in any order (e.g. -p heartbeat -c red -b 50%%).\n"
            "  -h, --help     Show this help message\n"
            "  -v, --version  Show version information\n",
            prog, prog, prog, prog, prog, prog,
            prog, prog, prog, prog, prog);

    fprintf(out,
            "\n"
            "Examples:\n"
            "  %s -l\n"
            "  %s status:green on -b 50%%\n"
            "  %s status:green -p 250 750\n"
            "  %s rgb:indicator -p heartbeat -c red -b 50%%\n"
            "  %s rgb:indicator off\n",
            prog, prog, prog, prog, prog);
}

static int parse_u32_slice(const char *s, size_t len, uint32_t *out)
{
    uint64_t acc = 0;

    if (!s || len == 0u)
        return 0;

    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c < '0' || c > '9')
            return 0;
        acc = acc * 10u + (uint64_t)(c - '0');
        if (acc > UINT32_MAX)
            return 0;
    }

    *out = (uint32_t)acc;
    return 1;
}

static int parse_u8(const char *s, uint8_t *out)
{
    uint32_t val = 0;

    if (!parse_u32_slice(s, strlen(s), &val) || val > 255u)
        return 0;

    *out = (uint8_t)val;
    return 1;
}

static int parse_brightness_spec(const char *arg, uint32_t *val, int *is_pct)
{
    size_t len = strlen(arg);

    if (len > 0u && arg[len - 1u] == '%') {
        if (!parse_u32_slice(arg, len - 1u, val) || *val > 100u)
            return 0;
        *is_pct = 1;
        return 1;
    }

    if (!parse_u32_slice(arg, len, val))
        return 0;
    *is_pct = 0;
    return 1;
}

static int print_brightness(const sysled_t *led, const char *led_name)
{
    const sysled_device_t *info = sysled_get_info(led);
    uint32_t raw = 0;
    uint8_t pct = 0;
    uint32_t max_br = (info->max_brightness > 0u) ? info->max_brightness : 1u;
    int rc;

    rc = sysled_get_brightness(led, &raw);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to read brightness of '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    rc = sysled_get_brightness_percent(led, &pct);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to read brightness of '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    printf("%u/%u (%u%%)\n", (unsigned)raw, (unsigned)max_br, (unsigned)pct);
    return EXIT_SUCCESS;
}

static int print_rgb(const sysled_t *led, const char *led_name)
{
    sysled_rgb_t rgb = SYSLED_COLOR_OFF;
    int rc = sysled_get_rgb(led, &rgb);

    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to read RGB of '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    printf("r=%u g=%u b=%u\n", (unsigned)rgb.r, (unsigned)rgb.g, (unsigned)rgb.b);
    return EXIT_SUCCESS;
}

static int print_channels(const sysled_t *led, const char *led_name)
{
    const sysled_device_t *info = sysled_get_info(led);
    uint32_t *vals;
    int rc;

    if (info->channel_count == 0u) {
        fprintf(stderr, "sysledctl: failed to read channels of '%s': %s\n",
                led_name, sysled_strerror(SYSLED_ERR_UNSUPPORTED));
        return EXIT_FAILURE;
    }

    vals = calloc(info->channel_count, sizeof(*vals));
    if (!vals) {
        fprintf(stderr, "sysledctl: out of memory\n");
        return EXIT_FAILURE;
    }

    rc = sysled_get_channels(led, vals, info->channel_count);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to read channels of '%s': %s\n",
                led_name, sysled_strerror(rc));
        free(vals);
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < info->channel_count; ++i)
        printf("%s%s=%u", (i > 0u) ? " " : "", info->channels[i], (unsigned)vals[i]);
    printf("\n");
    free(vals);
    return EXIT_SUCCESS;
}

static int print_status(const sysled_t *led)
{
    const sysled_device_t *info = sysled_get_info(led);
    uint32_t max_br = (info->max_brightness > 0u) ? info->max_brightness : 1u;
    uint32_t raw = 0;
    bool is_on = false;

    printf("led=%s type=%s", info->name, sysled_type_name(info->type));

    if ((info->capabilities & SYSLED_CAP_BRIGHTNESS) &&
        sysled_get_brightness(led, &raw) == SYSLED_OK) {
        printf(" brightness=%u/%u", (unsigned)raw, (unsigned)max_br);
    } else {
        printf(" max_brightness=%u", (unsigned)info->max_brightness);
    }

    if (sysled_get_state(led, &is_on) == SYSLED_OK)
        printf(" state=%s", is_on ? "on" : "off");

    if (info->channel_count > 0u && info->channels) {
        uint32_t *vals = calloc(info->channel_count, sizeof(*vals));
        printf(" channels=");
        if (vals && sysled_get_channels(led, vals, info->channel_count) == SYSLED_OK) {
            for (size_t c = 0; c < info->channel_count; ++c)
                printf("%s%s=%u", (c > 0u) ? "," : "",
                       info->channels[c], (unsigned)vals[c]);
        } else {
            for (size_t c = 0; c < info->channel_count; ++c)
                printf("%s%s", (c > 0u) ? "," : "", info->channels[c]);
        }
        free(vals);
    }

    printf("\n");
    return EXIT_SUCCESS;
}

static int cmd_colors(void)
{
    size_t count = 0;
    const sysled_named_color_t *colors = sysled_named_colors(&count);

    for (size_t i = 0; i < count; ++i) {
        printf("%-10s rgb=(%u,%u,%u)\n", colors[i].name,
               (unsigned)colors[i].rgb.r,
               (unsigned)colors[i].rgb.g,
               (unsigned)colors[i].rgb.b);
    }
    return EXIT_SUCCESS;
}

static int cmd_patterns(void)
{
    size_t count = 0;
    const sysled_named_pattern_t *patterns = sysled_named_patterns(&count);

    for (size_t i = 0; i < count; ++i) {
        const sysled_pattern_t *p = &patterns[i].pattern;

        switch (p->mode) {
        case SYSLED_PATTERN_OFF:
            printf("%-12s off\n", patterns[i].name);
            break;
        case SYSLED_PATTERN_SOLID:
            printf("%-12s solid\n", patterns[i].name);
            break;
        case SYSLED_PATTERN_TIMER:
            printf("%-12s on=%ums off=%ums\n",
                   patterns[i].name,
                   (unsigned)p->delay_on_ms,
                   (unsigned)p->delay_off_ms);
            break;
        case SYSLED_PATTERN_HEARTBEAT:
            printf("%-12s heartbeat\n", patterns[i].name);
            break;
        }
    }
    printf("%-12s <on_ms> <off_ms> (e.g. -p 250 750)\n", "custom");
    return EXIT_SUCCESS;
}

static int cmd_list(sysled_ctx_t *ctx)
{
    sysled_list_t list;
    int rc = sysled_discover(ctx, &list);

    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: discovery failed: %s\n", sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    if (list.count == 0u) {
        printf("No LEDs found.\n");
        sysled_list_free(&list);
        return EXIT_SUCCESS;
    }

    for (size_t i = 0; i < list.count; ++i) {
        const sysled_device_t *d = &list.items[i];

        printf("led=%-20s type=%-10s max=%u",
               d->name, sysled_type_name(d->type), (unsigned)d->max_brightness);

        if (d->channel_count > 0u && d->channels) {
            printf(" channels=");
            for (size_t c = 0; c < d->channel_count; ++c)
                printf("%s%s", (c > 0u) ? "," : "", d->channels[c]);
        }
        printf("\n");
    }

    sysled_list_free(&list);
    return EXIT_SUCCESS;
}

static int cmd_led_action(sysled_ctx_t *ctx, const char *prog,
                          int argc, char **argv)
{
    const char *led_name = argv[0];
    sysled_t *led = NULL;
    sysled_config_t cfg;
    uint32_t *chan_vals = NULL;
    int exit_code = EXIT_SUCCESS;
    int rc;

    rc = sysled_open(ctx, led_name, &led);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to open '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    /* Single-argument read-only queries */
    if (argc == 2) {
        const char *action = argv[1];
        if (strcmp(action, "status") == 0 || strcmp(action, "-s") == 0) {
            exit_code = print_status(led);
            sysled_close(led);
            return exit_code;
        }
        if (strcmp(action, "brightness") == 0 || strcmp(action, "-b") == 0) {
            exit_code = print_brightness(led, led_name);
            sysled_close(led);
            return exit_code;
        }
        if (strcmp(action, "rgb") == 0 || strcmp(action, "-r") == 0) {
            exit_code = print_rgb(led, led_name);
            sysled_close(led);
            return exit_code;
        }
        if (strcmp(action, "channels") == 0 || strcmp(action, "-C") == 0) {
            exit_code = print_channels(led, led_name);
            sysled_close(led);
            return exit_code;
        }
    }

    /* Parse one or more composable options in any order */
    memset(&cfg, 0, sizeof(cfg));
    for (int i = 1; i < argc; ) {
        const char *tok = argv[i];

        if (strcmp(tok, "on") == 0 || strcmp(tok, "off") == 0) {
            if (cfg.has_state) {
                fprintf(stderr, "sysledctl: conflicting on/off options\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            cfg.has_state = true;
            cfg.state = (strcmp(tok, "on") == 0);
            ++i;
        } else if (strcmp(tok, "brightness") == 0 || strcmp(tok, "-b") == 0) {
            uint32_t val = 0;
            int is_pct = 0;
            if (i + 1 >= argc) {
                fprintf(stderr, "sysledctl: '%s' requires a brightness value\n", tok);
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (cfg.has_brightness || cfg.has_brightness_pct) {
                fprintf(stderr, "sysledctl: duplicate brightness option\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (!parse_brightness_spec(argv[i + 1], &val, &is_pct)) {
                fprintf(stderr, "sysledctl: invalid brightness '%s'\n", argv[i + 1]);
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (is_pct) {
                cfg.has_brightness_pct = true;
                cfg.brightness_pct = (uint8_t)val;
            } else {
                cfg.has_brightness = true;
                cfg.brightness = val;
            }
            i += 2;
        } else if (strcmp(tok, "color") == 0 || strcmp(tok, "-c") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "sysledctl: '%s' requires a colour name\n", tok);
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (cfg.has_rgb || cfg.has_channels) {
                fprintf(stderr, "sysledctl: conflicting colour/channel options\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (sysled_rgb_from_name(argv[i + 1], &cfg.rgb) != SYSLED_OK) {
                fprintf(stderr, "sysledctl: unknown colour '%s' (run '%s -c' to list)\n",
                        argv[i + 1], prog);
                exit_code = EXIT_FAILURE;
                goto done;
            }
            cfg.has_rgb = true;
            i += 2;
        } else if (strcmp(tok, "rgb") == 0 || strcmp(tok, "-r") == 0) {
            uint8_t r = 0, g = 0, b = 0;
            if (cfg.has_rgb || cfg.has_channels) {
                fprintf(stderr, "sysledctl: conflicting colour/channel options\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (i + 3 < argc &&
                parse_u8(argv[i + 1], &r) &&
                parse_u8(argv[i + 2], &g) &&
                parse_u8(argv[i + 3], &b)) {
                cfg.has_rgb = true;
                cfg.rgb.r = r;
                cfg.rgb.g = g;
                cfg.rgb.b = b;
                i += 4;
            } else if (i + 1 < argc &&
                       sysled_rgb_from_name(argv[i + 1], &cfg.rgb) == SYSLED_OK) {
                cfg.has_rgb = true;
                i += 2;
            } else {
                fprintf(stderr, "sysledctl: '%s' expects <r> <g> <b> (0-255) or a colour name\n",
                        tok);
                exit_code = EXIT_FAILURE;
                goto done;
            }
        } else if (strcmp(tok, "channels") == 0 || strcmp(tok, "-C") == 0) {
            size_t count = 0;
            uint32_t dummy = 0;
            if (cfg.has_rgb || cfg.has_channels) {
                fprintf(stderr, "sysledctl: conflicting colour/channel options\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            while (i + 1 + (int)count < argc &&
                   parse_u32_slice(argv[i + 1 + (int)count],
                                   strlen(argv[i + 1 + (int)count]), &dummy)) {
                ++count;
            }
            if (count == 0u) {
                fprintf(stderr, "sysledctl: '%s' requires channel values\n", tok);
                exit_code = EXIT_FAILURE;
                goto done;
            }
            chan_vals = calloc(count, sizeof(*chan_vals));
            if (!chan_vals) {
                fprintf(stderr, "sysledctl: out of memory\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            for (size_t c = 0; c < count; ++c) {
                parse_u32_slice(argv[i + 1 + (int)c],
                                strlen(argv[i + 1 + (int)c]), &chan_vals[c]);
            }
            cfg.has_channels = true;
            cfg.channels = chan_vals;
            cfg.channel_count = count;
            i += 1 + (int)count;
        } else if (strcmp(tok, "pattern") == 0 || strcmp(tok, "-p") == 0) {
            uint32_t on_ms = 0;
            uint32_t off_ms = 0;
            if (cfg.has_pattern) {
                fprintf(stderr, "sysledctl: duplicate pattern option\n");
                exit_code = EXIT_FAILURE;
                goto done;
            }
            if (i + 2 < argc &&
                parse_u32_slice(argv[i + 1], strlen(argv[i + 1]), &on_ms) &&
                parse_u32_slice(argv[i + 2], strlen(argv[i + 2]), &off_ms)) {
                if (on_ms == 0u || off_ms == 0u) {
                    fprintf(stderr, "sysledctl: invalid custom pattern timings (expected positive ms)\n");
                    exit_code = EXIT_FAILURE;
                    goto done;
                }
                cfg.has_pattern = true;
                cfg.pattern = SYSLED_PAT_CUSTOM(on_ms, off_ms);
                i += 3;
            } else if (i + 1 < argc) {
                if (sysled_pattern_from_name(argv[i + 1], &cfg.pattern) != SYSLED_OK) {
                    fprintf(stderr, "sysledctl: unknown pattern '%s' (run '%s -p' to list)\n",
                            argv[i + 1], prog);
                    exit_code = EXIT_FAILURE;
                    goto done;
                }
                cfg.has_pattern = true;
                i += 2;
            } else {
                fprintf(stderr, "sysledctl: '%s' requires a pattern name or <on_ms> <off_ms>\n",
                        tok);
                exit_code = EXIT_FAILURE;
                goto done;
            }
        } else {
            fprintf(stderr, "sysledctl: unknown action or option '%s'\n", tok);
            exit_code = EXIT_FAILURE;
            goto done;
        }
    }

    rc = sysled_apply(led, &cfg);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to update '%s': %s\n",
                led_name, sysled_strerror(rc));
        exit_code = EXIT_FAILURE;
    }

done:
    free(chan_vals);
    sysled_close(led);
    return exit_code;
}

int main(int argc, char **argv)
{
    const char *prog = (argc > 0 && argv[0]) ? argv[0] : "sysledctl";
    int argi = 1;

    if (argc < 2) {
        print_usage(stderr, prog);
        return EXIT_FAILURE;
    }

    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_usage(stdout, prog);
        return EXIT_SUCCESS;
    }

    if (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--version") == 0) {
        printf("sysledctl %d.%d.%d (libsysled %s)\n",
               SYSLED_VERSION_MAJOR, SYSLED_VERSION_MINOR, SYSLED_VERSION_PATCH,
               sysled_version());
        return EXIT_SUCCESS;
    }

    if (argc == 2) {
        if (strcmp(argv[1], "colors") == 0 || strcmp(argv[1], "-c") == 0)
            return cmd_colors();
        if (strcmp(argv[1], "patterns") == 0 || strcmp(argv[1], "-p") == 0)
            return cmd_patterns();
        if (strcmp(argv[1], "list") != 0 && strcmp(argv[1], "-l") != 0) {
            if (argv[1][0] == '-')
                fprintf(stderr, "sysledctl: unknown option '%s'\n", argv[1]);
            print_usage(stderr, prog);
            return EXIT_FAILURE;
        }
    } else {
        if (strcmp(argv[argi], "--") == 0) {
            ++argi;
        } else if (argv[argi][0] == '-') {
            fprintf(stderr, "sysledctl: unknown option '%s'\n", argv[argi]);
            print_usage(stderr, prog);
            return EXIT_FAILURE;
        }
        if (argc - argi < 2) {
            print_usage(stderr, prog);
            return EXIT_FAILURE;
        }
    }

    int rem = argc - argi;

    sysled_ctx_t *ctx = NULL;
    int rc = sysled_init(&ctx);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: init failed: %s\n", sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    int exit_code = (rem == 1)
                        ? cmd_list(ctx)
                        : cmd_led_action(ctx, prog, rem, &argv[argi]);

    sysled_cleanup(ctx);
    return exit_code;
}

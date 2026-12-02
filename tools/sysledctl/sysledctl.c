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
            "  %s list\n"
            "  %s <led> on [-b <value|pct%%>]\n"
            "  %s <led> off\n"
            "  %s <led> status\n"
            "  %s <led> brightness [<value|pct%%>]\n"
            "  %s <led> -b [<value|pct%%>]\n"
            "  %s <led> rgb [<r> <g> <b> [-b <value|pct%%>]]\n"
            "  %s <led> channels [<v1> <v2> ...]\n"
            "\n"
            "Options:\n"
            "  -h, --help  Show this help message\n",
            prog, prog, prog, prog, prog, prog, prog, prog);
}

static int parse_u32_slice(const char *s, size_t len, uint32_t *out)
{
    uint64_t acc = 0;

    if (!s || len == 0)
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

static int parse_brightness_spec(const char *arg, uint32_t *val, int *is_pct)
{
    size_t len = strlen(arg);

    if (len > 0 && arg[len - 1u] == '%') {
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

static int apply_brightness_arg(sysled_t *led, const char *led_name, const char *arg)
{
    uint32_t val = 0;
    int is_pct = 0;
    int rc;

    if (!parse_brightness_spec(arg, &val, &is_pct)) {
        fprintf(stderr, "sysledctl: invalid brightness '%s'\n", arg);
        return EXIT_FAILURE;
    }

    rc = is_pct ? sysled_set_brightness_percent(led, (uint8_t)val)
                : sysled_set_brightness(led, val);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to set brightness of '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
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

static int handle_rgb(sysled_t *led, const char *led_name,
                      const char *prog, int argc, char **argv)
{
    int rc;

    if (argc == 2) {
        sysled_rgb_t rgb = { 0, 0, 0 };
        rc = sysled_get_rgb(led, &rgb);
        if (rc != SYSLED_OK) {
            fprintf(stderr, "sysledctl: failed to read RGB of '%s': %s\n",
                    led_name, sysled_strerror(rc));
            return EXIT_FAILURE;
        }
        printf("r=%u g=%u b=%u\n", (unsigned)rgb.r, (unsigned)rgb.g, (unsigned)rgb.b);
        return EXIT_SUCCESS;
    }

    if (argc != 5 && !(argc == 7 && strcmp(argv[5], "-b") == 0)) {
        print_usage(stderr, prog);
        return EXIT_FAILURE;
    }

    sysled_rgb_t rgb = { 0, 0, 0 };
    if (!parse_u32_slice(argv[2], strlen(argv[2]), &rgb.r) ||
        !parse_u32_slice(argv[3], strlen(argv[3]), &rgb.g) ||
        !parse_u32_slice(argv[4], strlen(argv[4]), &rgb.b)) {
        fprintf(stderr, "sysledctl: invalid RGB channel values\n");
        return EXIT_FAILURE;
    }

    uint32_t br_val = 0;
    int br_is_pct = 0;
    if (argc == 7 && !parse_brightness_spec(argv[6], &br_val, &br_is_pct)) {
        fprintf(stderr, "sysledctl: invalid brightness '%s'\n", argv[6]);
        return EXIT_FAILURE;
    }

    rc = sysled_set_rgb(led, rgb);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to set RGB of '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    if (argc == 7)
        return apply_brightness_arg(led, led_name, argv[6]);

    return EXIT_SUCCESS;
}

static int handle_channels(sysled_t *led, const char *led_name, int argc, char **argv)
{
    const sysled_device_t *info = sysled_get_info(led);
    int rc;

    if (argc == 2) {
        if (info->channel_count == 0u) {
            fprintf(stderr, "sysledctl: failed to read channels of '%s': %s\n",
                    led_name, sysled_strerror(SYSLED_ERR_UNSUPPORTED));
            return EXIT_FAILURE;
        }

        uint32_t *vals = calloc(info->channel_count, sizeof(*vals));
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

        for (size_t i = 0; i < info->channel_count; ++i) {
            printf("%s%s=%u", (i > 0u) ? " " : "",
                   info->channels[i], (unsigned)vals[i]);
        }
        printf("\n");
        free(vals);
        return EXIT_SUCCESS;
    }

    size_t count = (size_t)(argc - 2);
    uint32_t *vals = calloc(count, sizeof(*vals));
    if (!vals) {
        fprintf(stderr, "sysledctl: out of memory\n");
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < count; ++i) {
        if (!parse_u32_slice(argv[2 + (int)i], strlen(argv[2 + (int)i]), &vals[i])) {
            fprintf(stderr, "sysledctl: invalid channel value '%s'\n", argv[2 + (int)i]);
            free(vals);
            return EXIT_FAILURE;
        }
    }

    rc = sysled_set_channels(led, vals, count);
    free(vals);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to set channels of '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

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

    if (list.count == 0) {
        printf("No LEDs found.\n");
        sysled_list_free(&list);
        return EXIT_SUCCESS;
    }

    for (size_t i = 0; i < list.count; ++i) {
        const sysled_device_t *d = &list.items[i];

        printf("%-24s type=%-10s max=%u",
               d->name, sysled_type_name(d->type), (unsigned)d->max_brightness);

        if (d->channel_count > 0 && d->channels) {
            printf(" channels=");
            for (size_t c = 0; c < d->channel_count; ++c)
                printf("%s%s", (c > 0) ? "," : "", d->channels[c]);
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
    const char *action = argv[1];
    sysled_t *led = NULL;
    int rc = sysled_open(ctx, led_name, &led);
    int exit_code = EXIT_SUCCESS;

    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to open '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    if (strcmp(action, "on") == 0) {
        if (argc == 2) {
            rc = sysled_on(led);
            if (rc != SYSLED_OK) {
                fprintf(stderr, "sysledctl: failed to turn '%s' on: %s\n",
                        led_name, sysled_strerror(rc));
                exit_code = EXIT_FAILURE;
            }
        } else if (argc == 4 && strcmp(argv[2], "-b") == 0) {
            uint32_t br_val = 0;
            int br_is_pct = 0;
            if (!parse_brightness_spec(argv[3], &br_val, &br_is_pct)) {
                fprintf(stderr, "sysledctl: invalid brightness '%s'\n", argv[3]);
                exit_code = EXIT_FAILURE;
            } else {
                rc = sysled_on(led);
                if (rc != SYSLED_OK) {
                    fprintf(stderr, "sysledctl: failed to turn '%s' on: %s\n",
                            led_name, sysled_strerror(rc));
                    exit_code = EXIT_FAILURE;
                } else {
                    exit_code = apply_brightness_arg(led, led_name, argv[3]);
                }
            }
        } else {
            print_usage(stderr, prog);
            exit_code = EXIT_FAILURE;
        }
    } else if (strcmp(action, "off") == 0) {
        if (argc != 2) {
            print_usage(stderr, prog);
            exit_code = EXIT_FAILURE;
        } else {
            rc = sysled_off(led);
            if (rc != SYSLED_OK) {
                fprintf(stderr, "sysledctl: failed to turn '%s' off: %s\n",
                        led_name, sysled_strerror(rc));
                exit_code = EXIT_FAILURE;
            }
        }
    } else if (strcmp(action, "brightness") == 0 || strcmp(action, "-b") == 0) {
        if (argc == 2) {
            exit_code = print_brightness(led, led_name);
        } else if (argc == 3) {
            exit_code = apply_brightness_arg(led, led_name, argv[2]);
        } else {
            print_usage(stderr, prog);
            exit_code = EXIT_FAILURE;
        }
    } else if (strcmp(action, "rgb") == 0) {
        exit_code = handle_rgb(led, led_name, prog, argc, argv);
    } else if (strcmp(action, "channels") == 0) {
        exit_code = handle_channels(led, led_name, argc, argv);
    } else if (strcmp(action, "status") == 0) {
        if (argc != 2) {
            print_usage(stderr, prog);
            exit_code = EXIT_FAILURE;
        } else {
            const sysled_device_t *info = sysled_get_info(led);
            uint32_t max_br = (info->max_brightness > 0u) ? info->max_brightness : 1u;
            uint32_t raw = 0;
            bool is_on = false;

            printf("name=%s type=%s", info->name, sysled_type_name(info->type));

            if ((info->capabilities & SYSLED_CAP_BRIGHTNESS) &&
                sysled_get_brightness(led, &raw) == SYSLED_OK) {
                printf(" brightness=%u/%u", (unsigned)raw, (unsigned)max_br);
            } else {
                printf(" max_brightness=%u", (unsigned)info->max_brightness);
            }

            if (sysled_get_state(led, &is_on) == SYSLED_OK)
                printf(" state=%s", is_on ? "on" : "off");

            if (info->channel_count > 0 && info->channels) {
                uint32_t *vals = calloc(info->channel_count, sizeof(*vals));
                printf(" channels=");
                if (vals && sysled_get_channels(led, vals, info->channel_count) == SYSLED_OK) {
                    for (size_t c = 0; c < info->channel_count; ++c)
                        printf("%s%s=%u", (c > 0) ? "," : "",
                               info->channels[c], (unsigned)vals[c]);
                } else {
                    for (size_t c = 0; c < info->channel_count; ++c)
                        printf("%s%s", (c > 0) ? "," : "", info->channels[c]);
                }
                free(vals);
            }
            printf("\n");
        }
    } else {
        fprintf(stderr,
                "sysledctl: unknown action '%s' (expected: on, off, status, brightness, -b, rgb, channels)\n",
                action);
        exit_code = EXIT_FAILURE;
    }

    sysled_close(led);
    return exit_code;
}

int main(int argc, char **argv)
{
    const char *prog = (argc > 0 && argv[0]) ? argv[0] : "sysledctl";
    int argi = 1;

    while (argi < argc) {
        if (strcmp(argv[argi], "-h") == 0 || strcmp(argv[argi], "--help") == 0) {
            print_usage(stdout, prog);
            return EXIT_SUCCESS;
        }
        if (strcmp(argv[argi], "--") == 0) {
            ++argi;
            break;
        }
        if (argv[argi][0] == '-') {
            fprintf(stderr, "sysledctl: unknown option '%s'\n", argv[argi]);
            print_usage(stderr, prog);
            return EXIT_FAILURE;
        }
        break;
    }

    int rem = argc - argi;
    if (rem < 1) {
        print_usage(stderr, prog);
        return EXIT_FAILURE;
    }

    if (rem == 1 && strcmp(argv[argi], "list") != 0) {
        print_usage(stderr, prog);
        return EXIT_FAILURE;
    }

    sysled_ctx_t *ctx = NULL;
    int rc = sysled_init(&ctx);
    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: init failed: %s\n", sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    int exit_code;
    if (rem == 1)
        exit_code = cmd_list(ctx);
    else
        exit_code = cmd_led_action(ctx, prog, rem, &argv[argi]);

    sysled_cleanup(ctx);
    return exit_code;
}

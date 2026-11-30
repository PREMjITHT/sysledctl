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
            "\n"
            "Options:\n"
            "  -h, --help  Show this help message\n",
            prog, prog, prog, prog, prog, prog);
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

static int apply_brightness_arg(sysled_t *led, const char *led_name, const char *arg)
{
    size_t len = strlen(arg);
    uint32_t val = 0;
    int rc;

    if (len > 0 && arg[len - 1u] == '%') {
        if (!parse_u32_slice(arg, len - 1u, &val) || val > 100u) {
            fprintf(stderr, "sysledctl: invalid brightness percentage '%s' (expected 0%%-100%%)\n",
                    arg);
            return EXIT_FAILURE;
        }
        rc = sysled_set_brightness_percent(led, (uint8_t)val);
    } else {
        if (!parse_u32_slice(arg, len, &val)) {
            fprintf(stderr, "sysledctl: invalid brightness value '%s'\n", arg);
            return EXIT_FAILURE;
        }
        rc = sysled_set_brightness(led, val);
    }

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
            exit_code = apply_brightness_arg(led, led_name, argv[3]);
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

            if (info->type == SYSLED_TYPE_SINGLE &&
                sysled_get_state(led, &is_on) == SYSLED_OK) {
                printf(" state=%s", is_on ? "on" : "off");
            } else if (info->channel_count > 0 && info->channels) {
                printf(" channels=");
                for (size_t c = 0; c < info->channel_count; ++c)
                    printf("%s%s", (c > 0) ? "," : "", info->channels[c]);
            }
            printf("\n");
        }
    } else {
        fprintf(stderr,
                "sysledctl: unknown action '%s' (expected: on, off, status, brightness, -b)\n",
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

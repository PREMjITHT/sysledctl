/* SPDX-License-Identifier: MIT */
/*
 * sysledctl.c - Simple CLI tool built on libsysled for listing LEDs and
 * turning solo (single-channel) LEDs ON/OFF.
 */

#include "sysled/sysled.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(FILE *out, const char *prog)
{
    fprintf(out,
            "Usage:\n"
            "  %s list\n"
            "  %s <led> on\n"
            "  %s <led> off\n"
            "  %s <led> status\n"
            "\n"
            "Options:\n"
            "  -h, --help  Show this help message\n",
            prog, prog, prog, prog);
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

static int cmd_led_action(sysled_ctx_t *ctx, const char *led_name, const char *action)
{
    sysled_t *led = NULL;
    int rc = sysled_open(ctx, led_name, &led);

    if (rc != SYSLED_OK) {
        fprintf(stderr, "sysledctl: failed to open '%s': %s\n",
                led_name, sysled_strerror(rc));
        return EXIT_FAILURE;
    }

    if (strcmp(action, "on") == 0) {
        rc = sysled_on(led);
        if (rc != SYSLED_OK) {
            fprintf(stderr, "sysledctl: failed to turn '%s' on: %s\n",
                    led_name, sysled_strerror(rc));
            sysled_close(led);
            return EXIT_FAILURE;
        }
    } else if (strcmp(action, "off") == 0) {
        rc = sysled_off(led);
        if (rc != SYSLED_OK) {
            fprintf(stderr, "sysledctl: failed to turn '%s' off: %s\n",
                    led_name, sysled_strerror(rc));
            sysled_close(led);
            return EXIT_FAILURE;
        }
    } else if (strcmp(action, "status") == 0) {
        const sysled_device_t *info = sysled_get_info(led);
        bool is_on = false;

        printf("name=%s type=%s max_brightness=%u",
               info->name,
               sysled_type_name(info->type),
               (unsigned)info->max_brightness);

        if (info->type == SYSLED_TYPE_SINGLE) {
            rc = sysled_get_state(led, &is_on);
            if (rc != SYSLED_OK) {
                printf("\n");
                fprintf(stderr, "sysledctl: failed to read state of '%s': %s\n",
                        led_name, sysled_strerror(rc));
                sysled_close(led);
                return EXIT_FAILURE;
            }
            printf(" state=%s", is_on ? "on" : "off");
        } else if (info->channel_count > 0 && info->channels) {
            printf(" channels=");
            for (size_t c = 0; c < info->channel_count; ++c)
                printf("%s%s", (c > 0) ? "," : "", info->channels[c]);
        }
        printf("\n");
    } else {
        fprintf(stderr, "sysledctl: unknown action '%s' (expected: on, off, status)\n",
                action);
        sysled_close(led);
        return EXIT_FAILURE;
    }

    sysled_close(led);
    return EXIT_SUCCESS;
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
    if (rem < 1 || rem > 2) {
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
        exit_code = cmd_led_action(ctx, argv[argi], argv[argi + 1]);

    sysled_cleanup(ctx);
    return exit_code;
}

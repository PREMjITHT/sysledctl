/* SPDX-License-Identifier: MIT */
/*
 * test_solo.c - Mock-sysfs tests for SysLED solo (single-channel) ON/OFF control.
 */

#define _POSIX_C_SOURCE 200809L

#include "discovery/discovery_internal.h"
#include "sysled/sysled.h"

#include <assert.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_file(const char *path, const char *content)
{
    FILE *fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(content, fp);
    fclose(fp);
}

static void read_file_str(const char *path, char *buf, size_t size)
{
    FILE *fp = fopen(path, "r");
    assert(fp != NULL);
    size_t n = fread(buf, 1u, size - 1u, fp);
    buf[n] = '\0';
    fclose(fp);
}

static void make_dir(const char *path)
{
    assert(mkdir(path, 0700) == 0);
}

static void write_attr(const char *led_dir, const char *attr, const char *content)
{
    char path[512];
    int n = snprintf(path, sizeof(path), "%s/%s", led_dir, attr);
    assert(n > 0 && (size_t)n < sizeof(path));
    write_file(path, content);
}

static void assert_attr(const char *led_dir, const char *attr, const char *expected)
{
    char path[512];
    char actual[64];
    int n = snprintf(path, sizeof(path), "%s/%s", led_dir, attr);
    assert(n > 0 && (size_t)n < sizeof(path));
    read_file_str(path, actual, sizeof(actual));
    if (strcmp(actual, expected) != 0) {
        fprintf(stderr, "Mismatch for %s: got \"%s\", expected \"%s\"\n",
                path, actual, expected);
        abort();
    }
}

static void rm_tree(const char *path)
{
    struct stat st;

    if (lstat(path, &st) != 0)
        return;

    if (S_ISDIR(st.st_mode)) {
        DIR *dir = opendir(path);
        if (dir) {
            struct dirent *ent;
            while ((ent = readdir(dir)) != NULL) {
                char child[512];
                if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
                    continue;
                snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
                rm_tree(child);
            }
            closedir(dir);
        }
        rmdir(path);
    } else {
        unlink(path);
    }
}

static void test_solo_on_off_and_state(const char *root)
{
    char led_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    const sysled_device_t *info;
    bool is_on = false;

    snprintf(led_dir, sizeof(led_dir), "%s/status:green", root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "max_brightness", "255\n");
    write_attr(led_dir, "trigger", "none [timer]\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);
    assert(sysled_open(ctx, "status:green", &led) == SYSLED_OK);
    assert(led != NULL);

    info = sysled_get_info(led);
    assert(info != NULL);
    assert(info->type == SYSLED_TYPE_SINGLE);
    assert(info->max_brightness == 255);
    assert(strcmp(info->name, "status:green") == 0);

    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == false);

    /* Turn ON: resets trigger to none and writes max_brightness */
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(led_dir, "trigger", "none");
    assert_attr(led_dir, "brightness", "255");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == true);

    /* Turn OFF: resets trigger to none and writes 0 */
    write_attr(led_dir, "trigger", "heartbeat");
    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(led_dir, "trigger", "none");
    assert_attr(led_dir, "brightness", "0");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == false);

    /* sysled_set_state toggles ON, and sysled_close must preserve ON state */
    assert(sysled_set_state(led, true) == SYSLED_OK);
    assert_attr(led_dir, "brightness", "255");

    sysled_close(led);
    assert_attr(led_dir, "brightness", "255");

    sysled_cleanup(ctx);
}

static void test_binary_and_fallback_solo_leds(const char *root)
{
    char bin_dir[320];
    char nomax_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    bool is_on = false;

    /* Binary solo LED (max_brightness=1, no trigger attribute) */
    snprintf(bin_dir, sizeof(bin_dir), "%s/pwr:binary", root);
    make_dir(bin_dir);
    write_attr(bin_dir, "brightness", "0");
    write_attr(bin_dir, "max_brightness", "1");

    /* Solo LED without max_brightness (must safely fall back to 1) */
    snprintf(nomax_dir, sizeof(nomax_dir), "%s/led:nomax", root);
    make_dir(nomax_dir);
    write_attr(nomax_dir, "brightness", "0");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    assert(sysled_open(ctx, "pwr:binary", &led) == SYSLED_OK);
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(bin_dir, "brightness", "1");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == true);
    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(bin_dir, "brightness", "0");
    sysled_close(led);

    assert(sysled_open(ctx, "led:nomax", &led) == SYSLED_OK);
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(nomax_dir, "brightness", "1");
    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(nomax_dir, "brightness", "0");
    sysled_close(led);

    sysled_cleanup(ctx);
}

static void test_unsupported_led_types(const char *root)
{
    char dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    bool is_on = false;

    /* RGB LED */
    snprintf(dir, sizeof(dir), "%s/rgb:main", root);
    make_dir(dir);
    write_attr(dir, "brightness", "0");
    write_attr(dir, "max_brightness", "255");
    write_attr(dir, "multi_index", "red green blue\n");
    write_attr(dir, "multi_intensity", "0 0 0\n");

    /* >3-channel multicolour LED */
    snprintf(dir, sizeof(dir), "%s/multi:rgbw", root);
    make_dir(dir);
    write_attr(dir, "brightness", "0");
    write_attr(dir, "multi_index", "red green blue white\n");
    write_attr(dir, "multi_intensity", "0 0 0 0\n");

    /* Unknown/empty LED */
    snprintf(dir, sizeof(dir), "%s/empty:led", root);
    make_dir(dir);

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    const char *multi_leds[] = { "rgb:main", "multi:rgbw" };
    for (size_t i = 0; i < sizeof(multi_leds) / sizeof(multi_leds[0]); ++i) {
        assert(sysled_open(ctx, multi_leds[i], &led) == SYSLED_OK);
        /* Multicolour LEDs support on/off/get_state uniformly */
        assert(sysled_on(led) == SYSLED_OK);
        assert(sysled_get_state(led, &is_on) == SYSLED_OK);
        assert(is_on == true);
        assert(sysled_off(led) == SYSLED_OK);
        assert(sysled_get_state(led, &is_on) == SYSLED_OK);
        assert(is_on == false);
        sysled_close(led);
    }

    assert(sysled_open(ctx, "empty:led", &led) == SYSLED_OK);
    assert(sysled_on(led) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_off(led) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_state(led, true) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_get_state(led, &is_on) == SYSLED_ERR_UNSUPPORTED);
    sysled_close(led);

    sysled_cleanup(ctx);
}

static void test_errors_and_hotplug(const char *root)
{
    char dir[320];
    char br_path[384];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    bool is_on = false;

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* Invalid arguments */
    assert(sysled_open(NULL, "x", &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, NULL, &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, "", &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, ".", &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, "..", &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, "../escape", &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, "a/b", &led) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_open(ctx, "x", NULL) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_info(NULL) == NULL);
    assert(sysled_on(NULL) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_off(NULL) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_state(NULL, &is_on) == SYSLED_ERR_INVALID_ARG);

    /* Missing LED */
    assert(sysled_open(ctx, "does_not_exist", &led) == SYSLED_ERR_NOT_FOUND);
    assert(led == NULL);

    /* Permission error on read-only brightness (skip when running as root) */
    snprintf(dir, sizeof(dir), "%s/ro:led", root);
    make_dir(dir);
    write_attr(dir, "brightness", "0");
    snprintf(br_path, sizeof(br_path), "%s/brightness", dir);
    if (geteuid() != 0) {
        assert(chmod(br_path, 0444) == 0);
        assert(sysled_open(ctx, "ro:led", &led) == SYSLED_OK);
        assert(sysled_on(led) == SYSLED_ERR_PERMISSION);
        sysled_close(led);
        assert(chmod(br_path, 0600) == 0);
    }

    /* Hotplug disappearance between open and on/off */
    snprintf(dir, sizeof(dir), "%s/temp:led", root);
    make_dir(dir);
    write_attr(dir, "brightness", "0");
    assert(sysled_open(ctx, "temp:led", &led) == SYSLED_OK);
    rm_tree(dir);
    assert(sysled_on(led) == SYSLED_ERR_NOT_FOUND);
    assert(sysled_off(led) == SYSLED_ERR_NOT_FOUND);
    assert(sysled_get_state(led, &is_on) == SYSLED_ERR_NOT_FOUND);
    sysled_close(led);

    sysled_close(NULL);
    sysled_cleanup(ctx);
}

int main(void)
{
    char tmpl[] = "/tmp/sysled_solo_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    test_solo_on_off_and_state(root);
    test_binary_and_fallback_solo_leds(root);
    test_unsupported_led_types(root);
    test_errors_and_hotplug(root);

    rm_tree(root);
    printf("All SysLED solo ON/OFF tests passed.\n");
    return 0;
}

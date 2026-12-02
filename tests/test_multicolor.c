/* SPDX-License-Identifier: MIT */
/*
 * test_multicolor.c - Mock-sysfs tests for SysLED multicolour, auto-scaled RGB,
 * and predefined named colours.
 */

#define _POSIX_C_SOURCE 200809L

#include "internal.h"
#include "sysled/sysled.h"

#include <assert.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdint.h>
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
    char actual[128];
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

static void test_named_colors(void)
{
    size_t count = 0;
    const sysled_named_color_t *colors = sysled_named_colors(&count);
    sysled_rgb_t rgb = SYSLED_COLOR_OFF;

    assert(colors != NULL && count >= 11);

    /* Every listed colour resolves via sysled_rgb_from_name() */
    for (size_t i = 0; i < count; ++i) {
        assert(colors[i].name != NULL && colors[i].name[0] != '\0');
        assert(sysled_rgb_from_name(colors[i].name, &rgb) == SYSLED_OK);
        assert(rgb.r == colors[i].rgb.r &&
               rgb.g == colors[i].rgb.g &&
               rgb.b == colors[i].rgb.b);
    }

    /* Case-insensitive lookup */
    assert(sysled_rgb_from_name("RED", &rgb) == SYSLED_OK);
    assert(rgb.r == 255 && rgb.g == 0 && rgb.b == 0);
    assert(sysled_rgb_from_name("Amber", &rgb) == SYSLED_OK);
    assert(rgb.r == 255 && rgb.g == 191 && rgb.b == 0);

    /* Invalid lookups */
    assert(sysled_rgb_from_name(NULL, &rgb) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_rgb_from_name("", &rgb) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_rgb_from_name("unknowncolor", &rgb) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_rgb_from_name("red", NULL) == SYSLED_ERR_INVALID_ARG);
}

static void test_rgb_and_scaling(const char *root)
{
    char rgb_dir[320];
    char brg_dir[320];
    char hi_dir[320];
    char bin_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    sysled_rgb_t out = SYSLED_COLOR_OFF;
    bool is_on = false;

    /* Standard RGB (max=255) */
    snprintf(rgb_dir, sizeof(rgb_dir), "%s/rgb:std", root);
    make_dir(rgb_dir);
    write_attr(rgb_dir, "brightness", "0\n");
    write_attr(rgb_dir, "max_brightness", "255\n");
    write_attr(rgb_dir, "trigger", "none [timer]\n");
    write_attr(rgb_dir, "multi_index", "red green blue\n");
    write_attr(rgb_dir, "multi_intensity", "0 0 0\n");

    /* Reordered BRG (max=100) */
    snprintf(brg_dir, sizeof(brg_dir), "%s/rgb:brg100", root);
    make_dir(brg_dir);
    write_attr(brg_dir, "brightness", "0\n");
    write_attr(brg_dir, "max_brightness", "100\n");
    write_attr(brg_dir, "multi_index", "blue red green\n");
    write_attr(brg_dir, "multi_intensity", "0 0 0\n");

    /* High-res RGB (max=1000) */
    snprintf(hi_dir, sizeof(hi_dir), "%s/rgb:hi1000", root);
    make_dir(hi_dir);
    write_attr(hi_dir, "brightness", "0\n");
    write_attr(hi_dir, "max_brightness", "1000\n");
    write_attr(hi_dir, "multi_index", "red green blue\n");
    write_attr(hi_dir, "multi_intensity", "0 0 0\n");

    /* Binary RGB (max=1) */
    snprintf(bin_dir, sizeof(bin_dir), "%s/rgb:bin1", root);
    make_dir(bin_dir);
    write_attr(bin_dir, "brightness", "0\n");
    write_attr(bin_dir, "max_brightness", "1\n");
    write_attr(bin_dir, "multi_index", "red green blue\n");
    write_attr(bin_dir, "multi_intensity", "0 0 0\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* Standard RGB: ON from all-zero lights all channels */
    assert(sysled_open(ctx, "rgb:std", &led) == SYSLED_OK);
    assert(sysled_get_state(led, &is_on) == SYSLED_OK && !is_on);
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(rgb_dir, "trigger", "none");
    assert_attr(rgb_dir, "multi_intensity", "255 255 255");
    assert_attr(rgb_dir, "brightness", "255");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK && is_on);

    /* Predefined constant via the same sysled_set_rgb() */
    assert(sysled_set_rgb(led, SYSLED_COLOR_AMBER) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");
    assert_attr(rgb_dir, "brightness", "255");
    assert(sysled_get_rgb(led, &out) == SYSLED_OK);
    assert(out.r == 255 && out.g == 191 && out.b == 0);

    /* Custom RGB + off preserves colour + on restores colour */
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 255, 128, 64 }) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 128 64");
    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 128 64");
    assert_attr(rgb_dir, "brightness", "0");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK && !is_on);

    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 128 64");
    assert_attr(rgb_dir, "brightness", "255");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK && is_on);

    /* SYSLED_COLOR_OFF zeroes channels and brightness */
    assert(sysled_set_rgb(led, SYSLED_COLOR_OFF) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "0 0 0");
    assert_attr(rgb_dir, "brightness", "0");
    assert(sysled_set_brightness(led, 255) == SYSLED_OK);
    assert(sysled_get_state(led, &is_on) == SYSLED_OK && !is_on);
    sysled_close(led);

    /* Reordered BRG scaled to max=100: orange (255,128,0) -> blue=0, red=100, green=50 */
    assert(sysled_open(ctx, "rgb:brg100", &led) == SYSLED_OK);
    assert(sysled_set_rgb(led, SYSLED_COLOR_ORANGE) == SYSLED_OK);
    assert_attr(brg_dir, "multi_intensity", "0 100 50");
    assert_attr(brg_dir, "brightness", "100");
    assert(sysled_get_rgb(led, &out) == SYSLED_OK);
    assert(out.r == 255 && out.g == 128 && out.b == 0);
    sysled_close(led);

    /* High-res max=1000: RED -> 1000 0 0 */
    assert(sysled_open(ctx, "rgb:hi1000", &led) == SYSLED_OK);
    assert(sysled_set_rgb(led, SYSLED_COLOR_RED) == SYSLED_OK);
    assert_attr(hi_dir, "multi_intensity", "1000 0 0");
    assert_attr(hi_dir, "brightness", "1000");
    assert(sysled_get_rgb(led, &out) == SYSLED_OK);
    assert(out.r == 255 && out.g == 0 && out.b == 0);
    sysled_close(led);

    /* Binary max=1: CYAN -> 0 1 1 */
    assert(sysled_open(ctx, "rgb:bin1", &led) == SYSLED_OK);
    assert(sysled_set_rgb(led, SYSLED_COLOR_CYAN) == SYSLED_OK);
    assert_attr(bin_dir, "multi_intensity", "0 1 1");
    assert_attr(bin_dir, "brightness", "1");
    assert(sysled_get_rgb(led, &out) == SYSLED_OK);
    assert(out.r == 0 && out.g == 255 && out.b == 255);
    sysled_close(led);

    sysled_cleanup(ctx);
}

static void test_4ch_rgbw_and_non_rgb(const char *root)
{
    char rgbw_dir[320];
    char warm_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    uint32_t vals[4] = { 0 };
    sysled_rgb_t rgb = SYSLED_COLOR_OFF;

    /* 4-channel RGBW */
    snprintf(rgbw_dir, sizeof(rgbw_dir), "%s/multi:rgbw", root);
    make_dir(rgbw_dir);
    write_attr(rgbw_dir, "brightness", "0");
    write_attr(rgbw_dir, "max_brightness", "255");
    write_attr(rgbw_dir, "multi_index", "red green blue white\n");
    write_attr(rgbw_dir, "multi_intensity", "0 0 0 0\n");

    /* 4-channel non-RGB */
    snprintf(warm_dir, sizeof(warm_dir), "%s/multi:warm", root);
    make_dir(warm_dir);
    write_attr(warm_dir, "brightness", "0");
    write_attr(warm_dir, "max_brightness", "100");
    write_attr(warm_dir, "multi_index", "red amber yellow white\n");
    write_attr(warm_dir, "multi_intensity", "0 0 0 0\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* RGBW generic 4-channel set/get */
    assert(sysled_open(ctx, "multi:rgbw", &led) == SYSLED_OK);
    const uint32_t rgbw_in[4] = { 10, 20, 30, 40 };
    assert(sysled_set_channels(led, rgbw_in, 4) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "10 20 30 40");
    assert_attr(rgbw_dir, "brightness", "255");

    assert(sysled_get_channels(led, vals, 4) == SYSLED_OK);
    assert(vals[0] == 10 && vals[1] == 20 && vals[2] == 30 && vals[3] == 40);

    /* RGBW via sysled_set_rgb zeroes white */
    assert(sysled_set_rgb(led, SYSLED_COLOR_CYAN) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "0 255 255 0");
    assert(sysled_get_rgb(led, &rgb) == SYSLED_OK);
    assert(rgb.r == 0 && rgb.g == 255 && rgb.b == 255);

    /* Wrong channel count rejected */
    assert(sysled_set_channels(led, rgbw_in, 3) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_channels(led, vals, 3) == SYSLED_ERR_INVALID_ARG);

    /* Off preserves channels; on restores */
    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "0 255 255 0");
    assert_attr(rgbw_dir, "brightness", "0");
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "0 255 255 0");
    assert_attr(rgbw_dir, "brightness", "255");
    sysled_close(led);

    /* Non-RGB 4-channel: channels work, RGB returns UNSUPPORTED */
    assert(sysled_open(ctx, "multi:warm", &led) == SYSLED_OK);
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(warm_dir, "multi_intensity", "100 100 100 100");
    assert_attr(warm_dir, "brightness", "100");

    const uint32_t warm_in[4] = { 10, 50, 75, 100 };
    assert(sysled_set_channels(led, warm_in, 4) == SYSLED_OK);
    assert_attr(warm_dir, "multi_intensity", "10 50 75 100");
    assert(sysled_get_channels(led, vals, 4) == SYSLED_OK);
    assert(vals[0] == 10 && vals[1] == 50 && vals[2] == 75 && vals[3] == 100);

    const uint32_t oob[4] = { 0, 101, 0, 0 };
    assert(sysled_set_channels(led, oob, 4) == SYSLED_ERR_OUT_OF_RANGE);
    assert(sysled_set_rgb(led, SYSLED_COLOR_RED) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_get_rgb(led, &rgb) == SYSLED_ERR_UNSUPPORTED);

    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(warm_dir, "multi_intensity", "10 50 75 100");
    assert_attr(warm_dir, "brightness", "0");
    sysled_close(led);

    sysled_cleanup(ctx);
}

static void test_errors_permissions_and_hotplug(const char *root)
{
    char solo_dir[320];
    char empty_dir[320];
    char ro_dir[320];
    char mi_path[384];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    uint32_t vals[3] = { 0 };
    sysled_rgb_t rgb = SYSLED_COLOR_OFF;

    snprintf(solo_dir, sizeof(solo_dir), "%s/solo:led", root);
    make_dir(solo_dir);
    write_attr(solo_dir, "brightness", "0");
    write_attr(solo_dir, "max_brightness", "255");

    snprintf(empty_dir, sizeof(empty_dir), "%s/empty:led", root);
    make_dir(empty_dir);

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    const char *non_multi[] = { "solo:led", "empty:led" };
    for (size_t i = 0; i < sizeof(non_multi) / sizeof(non_multi[0]); ++i) {
        assert(sysled_open(ctx, non_multi[i], &led) == SYSLED_OK);
        assert(sysled_set_channels(led, vals, 3) == SYSLED_ERR_UNSUPPORTED);
        assert(sysled_get_channels(led, vals, 3) == SYSLED_ERR_UNSUPPORTED);
        assert(sysled_set_rgb(led, SYSLED_COLOR_RED) == SYSLED_ERR_UNSUPPORTED);
        assert(sysled_get_rgb(led, &rgb) == SYSLED_ERR_UNSUPPORTED);
        sysled_close(led);
    }

    assert(sysled_set_channels(NULL, vals, 3) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_channels(NULL, vals, 3) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_set_rgb(NULL, SYSLED_COLOR_RED) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_rgb(NULL, &rgb) == SYSLED_ERR_INVALID_ARG);

    snprintf(ro_dir, sizeof(ro_dir), "%s/ro:rgb", root);
    make_dir(ro_dir);
    write_attr(ro_dir, "brightness", "0");
    write_attr(ro_dir, "max_brightness", "255");
    write_attr(ro_dir, "multi_index", "red green blue\n");
    write_attr(ro_dir, "multi_intensity", "0 0 0\n");
    snprintf(mi_path, sizeof(mi_path), "%s/multi_intensity", ro_dir);

    if (geteuid() != 0) {
        assert(chmod(mi_path, 0444) == 0);
        assert(sysled_open(ctx, "ro:rgb", &led) == SYSLED_OK);
        assert(sysled_set_rgb(led, SYSLED_COLOR_RED) == SYSLED_ERR_PERMISSION);
        sysled_close(led);
        assert(chmod(mi_path, 0600) == 0);
    }

    assert(sysled_open(ctx, "ro:rgb", &led) == SYSLED_OK);
    rm_tree(ro_dir);
    assert(sysled_set_rgb(led, SYSLED_COLOR_RED) == SYSLED_ERR_NOT_FOUND);
    assert(sysled_get_rgb(led, &rgb) == SYSLED_ERR_NOT_FOUND);
    sysled_close(led);

    sysled_cleanup(ctx);
}

int main(void)
{
    char tmpl[] = "/tmp/sysled_multi_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    test_named_colors();
    test_rgb_and_scaling(root);
    test_4ch_rgbw_and_non_rgb(root);
    test_errors_permissions_and_hotplug(root);

    rm_tree(root);
    printf("All SysLED multicolour and RGB colour tests passed.\n");
    return 0;
}

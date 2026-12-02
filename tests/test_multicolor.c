/* SPDX-License-Identifier: MIT */
/*
 * test_multicolor.c - Mock-sysfs tests for SysLED multicolour and RGB control.
 */

#define _POSIX_C_SOURCE 200809L

#include "discovery/discovery_internal.h"
#include "sysled/sysled.h"

#include <assert.h>
#include <dirent.h>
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

static void test_standard_and_reordered_rgb(const char *root)
{
    char rgb_dir[320];
    char brg_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    sysled_rgb_t out = { 0, 0, 0 };

    /* Standard red green blue */
    snprintf(rgb_dir, sizeof(rgb_dir), "%s/rgb:std", root);
    make_dir(rgb_dir);
    write_attr(rgb_dir, "brightness", "0\n");
    write_attr(rgb_dir, "max_brightness", "255\n");
    write_attr(rgb_dir, "trigger", "none [timer]\n");
    write_attr(rgb_dir, "multi_index", "red green blue\n");
    write_attr(rgb_dir, "multi_intensity", "0 0 0\n");

    /* Reordered blue red green */
    snprintf(brg_dir, sizeof(brg_dir), "%s/rgb:brg", root);
    make_dir(brg_dir);
    write_attr(brg_dir, "brightness", "0\n");
    write_attr(brg_dir, "max_brightness", "255\n");
    write_attr(brg_dir, "multi_index", "blue red green\n");
    write_attr(brg_dir, "multi_intensity", "0 0 0\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* Standard RGB: ON when all channels are 0 lights all channels at max */
    bool is_on = false;
    assert(sysled_open(ctx, "rgb:std", &led) == SYSLED_OK);
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == false);
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(rgb_dir, "trigger", "none");
    assert_attr(rgb_dir, "multi_intensity", "255 255 255");
    assert_attr(rgb_dir, "brightness", "255");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == true);

    /* Standard RGB set/get + off preserves colour + on restores colour */
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 255, 128, 64 }) == SYSLED_OK);
    assert_attr(rgb_dir, "trigger", "none");
    assert_attr(rgb_dir, "multi_intensity", "255 128 64");
    assert_attr(rgb_dir, "brightness", "255");

    assert(sysled_get_rgb(led, &out) == SYSLED_OK);
    assert(out.r == 255 && out.g == 128 && out.b == 64);

    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 128 64");
    assert_attr(rgb_dir, "brightness", "0");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == false);

    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 128 64");
    assert_attr(rgb_dir, "brightness", "255");
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == true);

    /* Setting all zeros turns master brightness to 0; state is false even if brightness > 0 */
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 0, 0, 0 }) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "0 0 0");
    assert_attr(rgb_dir, "brightness", "0");
    assert(sysled_set_brightness(led, 255) == SYSLED_OK);
    assert(sysled_get_state(led, &is_on) == SYSLED_OK);
    assert(is_on == false);

    /* Out-of-range channel */
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 256, 0, 0 }) == SYSLED_ERR_OUT_OF_RANGE);
    sysled_close(led);

    /* Reordered BRG remaps r/g/b into slots 1, 2, 0 */
    assert(sysled_open(ctx, "rgb:brg", &led) == SYSLED_OK);
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 10, 20, 30 }) == SYSLED_OK);
    assert_attr(brg_dir, "multi_intensity", "30 10 20");
    assert_attr(brg_dir, "brightness", "255");

    assert(sysled_get_rgb(led, &out) == SYSLED_OK);
    assert(out.r == 10 && out.g == 20 && out.b == 30);

    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(brg_dir, "multi_intensity", "30 10 20");
    assert_attr(brg_dir, "brightness", "0");
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(brg_dir, "multi_intensity", "30 10 20");
    assert_attr(brg_dir, "brightness", "255");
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
    sysled_rgb_t rgb = { 0, 0, 0 };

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
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 100, 150, 200 }) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "100 150 200 0");
    assert(sysled_get_rgb(led, &rgb) == SYSLED_OK);
    assert(rgb.r == 100 && rgb.g == 150 && rgb.b == 200);

    /* Wrong channel count rejected */
    assert(sysled_set_channels(led, rgbw_in, 3) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_channels(led, vals, 3) == SYSLED_ERR_INVALID_ARG);

    /* Off preserves channel intensities and turns master brightness to 0 */
    assert(sysled_off(led) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "100 150 200 0");
    assert_attr(rgbw_dir, "brightness", "0");
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(rgbw_dir, "multi_intensity", "100 150 200 0");
    assert_attr(rgbw_dir, "brightness", "255");
    sysled_close(led);

    /* Non-RGB 4-channel: channels work, RGB returns UNSUPPORTED */
    assert(sysled_open(ctx, "multi:warm", &led) == SYSLED_OK);
    /* ON from all-zero lights all 4 channels to max_brightness (100) */
    assert(sysled_on(led) == SYSLED_OK);
    assert_attr(warm_dir, "multi_intensity", "100 100 100 100");
    assert_attr(warm_dir, "brightness", "100");

    const uint32_t warm_in[4] = { 10, 50, 75, 100 };
    assert(sysled_set_channels(led, warm_in, 4) == SYSLED_OK);
    assert_attr(warm_dir, "multi_intensity", "10 50 75 100");
    assert_attr(warm_dir, "brightness", "100");
    assert(sysled_get_channels(led, vals, 4) == SYSLED_OK);
    assert(vals[0] == 10 && vals[1] == 50 && vals[2] == 75 && vals[3] == 100);

    const uint32_t oob[4] = { 0, 101, 0, 0 };
    assert(sysled_set_channels(led, oob, 4) == SYSLED_ERR_OUT_OF_RANGE);
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 1, 2, 3 }) == SYSLED_ERR_UNSUPPORTED);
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
    sysled_rgb_t rgb = { 0, 0, 0 };

    snprintf(solo_dir, sizeof(solo_dir), "%s/solo:led", root);
    make_dir(solo_dir);
    write_attr(solo_dir, "brightness", "0");
    write_attr(solo_dir, "max_brightness", "255");

    snprintf(empty_dir, sizeof(empty_dir), "%s/empty:led", root);
    make_dir(empty_dir);

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* Solo and unknown LEDs reject multicolour/RGB calls */
    const char *non_multi[] = { "solo:led", "empty:led" };
    for (size_t i = 0; i < sizeof(non_multi) / sizeof(non_multi[0]); ++i) {
        assert(sysled_open(ctx, non_multi[i], &led) == SYSLED_OK);
        assert(sysled_set_channels(led, vals, 3) == SYSLED_ERR_UNSUPPORTED);
        assert(sysled_get_channels(led, vals, 3) == SYSLED_ERR_UNSUPPORTED);
        assert(sysled_set_rgb(led, rgb) == SYSLED_ERR_UNSUPPORTED);
        assert(sysled_get_rgb(led, &rgb) == SYSLED_ERR_UNSUPPORTED);
        sysled_close(led);
    }

    /* NULL arguments */
    assert(sysled_set_channels(NULL, vals, 3) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_channels(NULL, vals, 3) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_set_rgb(NULL, rgb) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_rgb(NULL, &rgb) == SYSLED_ERR_INVALID_ARG);

    /* Read-only multi_intensity permission error (skip when root) */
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
        assert(sysled_set_rgb(led, (sysled_rgb_t){ 1, 2, 3 }) == SYSLED_ERR_PERMISSION);
        sysled_close(led);
        assert(chmod(mi_path, 0600) == 0);
    }

    /* Hotplug disappearance between open and RGB set/get */
    assert(sysled_open(ctx, "ro:rgb", &led) == SYSLED_OK);
    rm_tree(ro_dir);
    assert(sysled_set_rgb(led, (sysled_rgb_t){ 1, 2, 3 }) == SYSLED_ERR_NOT_FOUND);
    assert(sysled_get_rgb(led, &rgb) == SYSLED_ERR_NOT_FOUND);
    sysled_close(led);

    sysled_cleanup(ctx);
}

int main(void)
{
    char tmpl[] = "/tmp/sysled_multi_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    test_standard_and_reordered_rgb(root);
    test_4ch_rgbw_and_non_rgb(root);
    test_errors_permissions_and_hotplug(root);

    rm_tree(root);
    printf("All SysLED multicolour tests passed.\n");
    return 0;
}

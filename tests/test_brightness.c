/* SPDX-License-Identifier: MIT */
/*
 * test_brightness.c - Mock-sysfs tests for SysLED brightness control.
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

static void test_raw_and_percent_brightness(const char *root)
{
    char pwm_dir[320];
    char hi_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    uint32_t raw = 0;
    uint8_t pct = 0;

    /* 0..255 PWM LED with trigger */
    snprintf(pwm_dir, sizeof(pwm_dir), "%s/pwm:led", root);
    make_dir(pwm_dir);
    write_attr(pwm_dir, "brightness", "0\n");
    write_attr(pwm_dir, "max_brightness", "255\n");
    write_attr(pwm_dir, "trigger", "none [timer]\n");

    /* 0..1000 high-resolution LED */
    snprintf(hi_dir, sizeof(hi_dir), "%s/hi:led", root);
    make_dir(hi_dir);
    write_attr(hi_dir, "brightness", "0");
    write_attr(hi_dir, "max_brightness", "1000");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    assert(sysled_open(ctx, "pwm:led", &led) == SYSLED_OK);

    /* Raw set/get + trigger reset */
    assert(sysled_set_brightness(led, 128) == SYSLED_OK);
    assert_attr(pwm_dir, "trigger", "none");
    assert_attr(pwm_dir, "brightness", "128");
    assert(sysled_get_brightness(led, &raw) == SYSLED_OK);
    assert(raw == 128);
    assert(sysled_get_brightness_percent(led, &pct) == SYSLED_OK);
    assert(pct == 50);

    /* Out of range raw value */
    assert(sysled_set_brightness(led, 256) == SYSLED_ERR_OUT_OF_RANGE);
    assert_attr(pwm_dir, "brightness", "128");

    /* Percentage scaling on 0..255 */
    assert(sysled_set_brightness_percent(led, 0) == SYSLED_OK);
    assert_attr(pwm_dir, "brightness", "0");
    assert(sysled_set_brightness_percent(led, 50) == SYSLED_OK);
    assert_attr(pwm_dir, "brightness", "128");
    assert(sysled_set_brightness_percent(led, 100) == SYSLED_OK);
    assert_attr(pwm_dir, "brightness", "255");
    assert(sysled_set_brightness_percent(led, 101) == SYSLED_ERR_INVALID_ARG);
    sysled_close(led);

    /* Percentage scaling on 0..1000 */
    assert(sysled_open(ctx, "hi:led", &led) == SYSLED_OK);
    assert(sysled_set_brightness_percent(led, 25) == SYSLED_OK);
    assert_attr(hi_dir, "brightness", "250");
    assert(sysled_get_brightness_percent(led, &pct) == SYSLED_OK);
    assert(pct == 25);
    assert(sysled_set_brightness(led, 1001) == SYSLED_ERR_OUT_OF_RANGE);
    sysled_close(led);

    sysled_cleanup(ctx);
}

static void test_rgb_master_binary_and_errors(const char *root)
{
    char rgb_dir[320];
    char bin_dir[320];
    char empty_dir[320];
    char ro_dir[320];
    char br_path[384];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    uint32_t raw = 0;
    uint8_t pct = 0;

    /* RGB LED: master brightness works without touching multi_intensity */
    snprintf(rgb_dir, sizeof(rgb_dir), "%s/rgb:main", root);
    make_dir(rgb_dir);
    write_attr(rgb_dir, "brightness", "0");
    write_attr(rgb_dir, "max_brightness", "255");
    write_attr(rgb_dir, "multi_index", "red green blue\n");
    write_attr(rgb_dir, "multi_intensity", "10 20 30\n");

    /* Binary / missing max_brightness LED (effective max=1) */
    snprintf(bin_dir, sizeof(bin_dir), "%s/bin:led", root);
    make_dir(bin_dir);
    write_attr(bin_dir, "brightness", "0");

    /* Empty LED (no brightness attribute) */
    snprintf(empty_dir, sizeof(empty_dir), "%s/empty:led", root);
    make_dir(empty_dir);

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* RGB master brightness */
    assert(sysled_open(ctx, "rgb:main", &led) == SYSLED_OK);
    assert(sysled_set_brightness(led, 200) == SYSLED_OK);
    assert_attr(rgb_dir, "brightness", "200");
    assert_attr(rgb_dir, "multi_intensity", "10 20 30\n");
    assert(sysled_get_brightness(led, &raw) == SYSLED_OK);
    assert(raw == 200);
    sysled_close(led);

    /* Missing max_brightness falls back to 1 */
    assert(sysled_open(ctx, "bin:led", &led) == SYSLED_OK);
    assert(sysled_set_brightness(led, 1) == SYSLED_OK);
    assert_attr(bin_dir, "brightness", "1");
    assert(sysled_get_brightness_percent(led, &pct) == SYSLED_OK);
    assert(pct == 100);
    assert(sysled_set_brightness(led, 2) == SYSLED_ERR_OUT_OF_RANGE);
    sysled_close(led);

    /* Unsupported empty LED */
    assert(sysled_open(ctx, "empty:led", &led) == SYSLED_OK);
    assert(sysled_set_brightness(led, 1) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_get_brightness(led, &raw) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_brightness_percent(led, 50) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_get_brightness_percent(led, &pct) == SYSLED_ERR_UNSUPPORTED);
    sysled_close(led);

    /* Invalid args */
    assert(sysled_set_brightness(NULL, 1) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_brightness(NULL, &raw) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_set_brightness_percent(NULL, 50) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_get_brightness_percent(NULL, &pct) == SYSLED_ERR_INVALID_ARG);

    /* Permission error on read-only brightness (skip when root) */
    snprintf(ro_dir, sizeof(ro_dir), "%s/ro:led", root);
    make_dir(ro_dir);
    write_attr(ro_dir, "brightness", "0");
    snprintf(br_path, sizeof(br_path), "%s/brightness", ro_dir);
    if (geteuid() != 0) {
        assert(chmod(br_path, 0444) == 0);
        assert(sysled_open(ctx, "ro:led", &led) == SYSLED_OK);
        assert(sysled_set_brightness(led, 1) == SYSLED_ERR_PERMISSION);
        sysled_close(led);
        assert(chmod(br_path, 0600) == 0);
    }

    /* Hotplug disappearance */
    assert(sysled_open(ctx, "bin:led", &led) == SYSLED_OK);
    rm_tree(bin_dir);
    assert(sysled_set_brightness(led, 1) == SYSLED_ERR_NOT_FOUND);
    assert(sysled_get_brightness(led, &raw) == SYSLED_ERR_NOT_FOUND);
    sysled_close(led);

    sysled_cleanup(ctx);
}

int main(void)
{
    char tmpl[] = "/tmp/sysled_brightness_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    test_raw_and_percent_brightness(root);
    test_rgb_master_binary_and_errors(root);

    rm_tree(root);
    printf("All SysLED brightness tests passed.\n");
    return 0;
}

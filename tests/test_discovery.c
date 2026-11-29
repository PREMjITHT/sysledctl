/* SPDX-License-Identifier: MIT */
/*
 * test_discovery.c - Mock-sysfs tests for SysLED discovery and classification.
 */

#define _POSIX_C_SOURCE 200809L

#include "discovery/discovery_internal.h"
#include "sysled/sysled.h"

#include <assert.h>
#include <dirent.h>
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

static const sysled_device_t *find_led(const sysled_list_t *list, const char *name)
{
    for (size_t i = 0; i < list->count; ++i) {
        if (strcmp(list->items[i].name, name) == 0)
            return &list->items[i];
    }
    return NULL;
}

static void test_missing_sysfs_dir(void)
{
    sysled_ctx_t *ctx = NULL;
    sysled_list_t list;
    int rc;

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, "/tmp/sysled_definitely_missing_dir_12345") == SYSLED_OK);

    rc = sysled_discover(ctx, &list);
    assert(rc == SYSLED_ERR_NOT_FOUND);
    assert(list.items == NULL);
    assert(list.count == 0);

    sysled_list_free(&list);
    sysled_cleanup(ctx);
}

static void test_empty_root_dir(void)
{
    char tmpl[] = "/tmp/sysled_empty_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    sysled_ctx_t *ctx = NULL;
    sysled_list_t list;

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    assert(sysled_discover(ctx, &list) == SYSLED_OK);
    assert(list.count == 0);
    assert(list.items == NULL);

    sysled_list_free(&list);
    sysled_cleanup(ctx);
    rm_tree(root);
}

static void test_discovery_and_classification(void)
{
    char tmpl[] = "/tmp/sysled_mock_XXXXXX";
    char *base = mkdtemp(tmpl);
    assert(base != NULL);

    char leds_root[256];
    char dev_target[256];
    char led_dir[320];

    snprintf(leds_root, sizeof(leds_root), "%s/leds", base);
    snprintf(dev_target, sizeof(dev_target), "%s/real_symlink_led", base);
    make_dir(leds_root);
    make_dir(dev_target);

    /* 1. Single-channel LED */
    snprintf(led_dir, sizeof(led_dir), "%s/status:green", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "max_brightness", "255\n");
    write_attr(led_dir, "trigger", "[none] timer\n");

    /* 2. Standard 3-channel RGB LED */
    snprintf(led_dir, sizeof(led_dir), "%s/rgb:indicator", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "max_brightness", "255\n");
    write_attr(led_dir, "multi_index", "red green blue\n");
    write_attr(led_dir, "multi_intensity", "0 0 0\n");

    /* 3. Reordered 3-channel RGB LED (via symlink, like real /sys/class/leds) */
    write_attr(dev_target, "brightness", "0\n");
    write_attr(dev_target, "max_brightness", "100\n");
    write_attr(dev_target, "multi_index", "blue red green\n");
    write_attr(dev_target, "multi_intensity", "10 20 30\n");
    snprintf(led_dir, sizeof(led_dir), "%s/rgb:symlinked", leds_root);
    assert(symlink(dev_target, led_dir) == 0);

    /* 4. Multicolour LED with >3 channels (RGBW: 4 channels, RGB-capable) */
    snprintf(led_dir, sizeof(led_dir), "%s/multi:rgbw", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "max_brightness", "255\n");
    write_attr(led_dir, "multi_index", "red green blue white\n");
    write_attr(led_dir, "multi_intensity", "0 0 0 0\n");

    /* 5. Multicolour LED with >3 channels (non-RGB: 4 channels, NOT RGB-capable) */
    snprintf(led_dir, sizeof(led_dir), "%s/multi:quad_warm", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "multi_index", "red amber yellow white\n");
    write_attr(led_dir, "multi_intensity", "0 12 34 56\n");

    /* 6. Incomplete multicolour metadata: multi_index without multi_intensity */
    snprintf(led_dir, sizeof(led_dir), "%s/bad:index_only", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "multi_index", "red green blue\n");

    /* 7. Incomplete multicolour metadata: multi_intensity without multi_index */
    snprintf(led_dir, sizeof(led_dir), "%s/bad:intensity_only", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "multi_intensity", "0 0 0\n");

    /* 8. Incomplete multicolour metadata: channel count mismatch */
    snprintf(led_dir, sizeof(led_dir), "%s/bad:mismatch", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "multi_index", "red green blue\n");
    write_attr(led_dir, "multi_intensity", "0 0\n");

    /* 9. Incomplete multicolour metadata: non-numeric intensity */
    snprintf(led_dir, sizeof(led_dir), "%s/bad:non_numeric", leds_root);
    make_dir(led_dir);
    write_attr(led_dir, "brightness", "0\n");
    write_attr(led_dir, "multi_index", "red green blue\n");
    write_attr(led_dir, "multi_intensity", "0 nope 0\n");

    /* 10. Empty LED device directory (no attributes) */
    snprintf(led_dir, sizeof(led_dir), "%s/empty:led", leds_root);
    make_dir(led_dir);

    /* 11. Broken symlink (simulates disappeared device; must be skipped safely) */
    snprintf(led_dir, sizeof(led_dir), "%s/vanished:led", leds_root);
    assert(symlink("/tmp/nonexistent_led_target_99999", led_dir) == 0);

    /* 12. Stray regular file inside root (must be ignored) */
    write_attr(leds_root, "stray_file", "ignore me\n");

    sysled_ctx_t *ctx = NULL;
    sysled_list_t list;

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(strcmp(sysled_ctx_get_root(ctx), SYSLED_DEFAULT_ROOT) == 0);
    assert(sysled_ctx_set_root(ctx, leds_root) == SYSLED_OK);

    assert(sysled_discover(ctx, &list) == SYSLED_OK);
    assert(list.count == 10);

    /* Verify single-channel LED */
    const sysled_device_t *d = find_led(&list, "status:green");
    assert(d != NULL);
    assert(d->type == SYSLED_TYPE_SINGLE);
    assert(d->max_brightness == 255);
    assert((d->capabilities & SYSLED_CAP_BRIGHTNESS) != 0);
    assert((d->capabilities & SYSLED_CAP_MAX_BRIGHTNESS) != 0);
    assert((d->capabilities & SYSLED_CAP_TRIGGER) != 0);
    assert((d->capabilities & SYSLED_CAP_MULTICOLOR) == 0);
    assert((d->capabilities & SYSLED_CAP_RGB) == 0);
    assert(d->channel_count == 0);
    assert(d->channels == NULL);

    /* Verify RGB LED */
    d = find_led(&list, "rgb:indicator");
    assert(d != NULL);
    assert(d->type == SYSLED_TYPE_RGB);
    assert(d->max_brightness == 255);
    assert((d->capabilities & SYSLED_CAP_MULTICOLOR) != 0);
    assert((d->capabilities & SYSLED_CAP_RGB) != 0);
    assert(d->channel_count == 3);
    assert(strcmp(d->channels[0], "red") == 0);
    assert(strcmp(d->channels[1], "green") == 0);
    assert(strcmp(d->channels[2], "blue") == 0);

    /* Verify symlinked reordered RGB LED */
    d = find_led(&list, "rgb:symlinked");
    assert(d != NULL);
    assert(d->type == SYSLED_TYPE_RGB);
    assert(d->max_brightness == 100);
    assert((d->capabilities & SYSLED_CAP_RGB) != 0);
    assert(d->channel_count == 3);
    assert(strcmp(d->channels[0], "blue") == 0);
    assert(strcmp(d->channels[1], "red") == 0);
    assert(strcmp(d->channels[2], "green") == 0);

    /* Verify >3 channel RGBW LED */
    d = find_led(&list, "multi:rgbw");
    assert(d != NULL);
    assert(d->type == SYSLED_TYPE_MULTICOLOR);
    assert((d->capabilities & SYSLED_CAP_MULTICOLOR) != 0);
    assert((d->capabilities & SYSLED_CAP_RGB) != 0);
    assert(d->channel_count == 4);
    assert(strcmp(d->channels[3], "white") == 0);

    /* Verify >3 channel non-RGB LED */
    d = find_led(&list, "multi:quad_warm");
    assert(d != NULL);
    assert(d->type == SYSLED_TYPE_MULTICOLOR);
    assert((d->capabilities & SYSLED_CAP_MULTICOLOR) != 0);
    assert((d->capabilities & SYSLED_CAP_RGB) == 0);
    assert(d->channel_count == 4);

    /* Verify incomplete multicolour devices */
    const char *bad_names[] = {
        "bad:index_only",
        "bad:intensity_only",
        "bad:mismatch",
        "bad:non_numeric",
    };
    for (size_t i = 0; i < sizeof(bad_names) / sizeof(bad_names[0]); ++i) {
        d = find_led(&list, bad_names[i]);
        assert(d != NULL);
        assert(d->type == SYSLED_TYPE_UNKNOWN);
        assert((d->capabilities & SYSLED_CAP_MULTICOLOR) == 0);
        assert((d->capabilities & SYSLED_CAP_RGB) == 0);
        assert(d->channel_count == 0);
        assert(d->channels == NULL);
    }

    /* Verify empty LED device directory */
    d = find_led(&list, "empty:led");
    assert(d != NULL);
    assert(d->type == SYSLED_TYPE_UNKNOWN);
    assert(d->capabilities == SYSLED_CAP_NONE);
    assert(d->channel_count == 0);

    /* Verify broken symlink and stray file were skipped */
    assert(find_led(&list, "vanished:led") == NULL);
    assert(find_led(&list, "stray_file") == NULL);

    /* Verify helpers & invalid args */
    assert(strcmp(sysled_type_name(SYSLED_TYPE_SINGLE), "single") == 0);
    assert(strcmp(sysled_type_name(SYSLED_TYPE_RGB), "rgb") == 0);
    assert(strcmp(sysled_type_name(SYSLED_TYPE_MULTICOLOR), "multicolor") == 0);
    assert(strcmp(sysled_type_name(SYSLED_TYPE_UNKNOWN), "unknown") == 0);
    assert(sysled_init(NULL) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_discover(NULL, &list) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_discover(ctx, NULL) == SYSLED_ERR_INVALID_ARG);

    sysled_list_free(&list);
    assert(list.items == NULL);
    assert(list.count == 0);
    sysled_list_free(&list); /* Idempotent double free */

    sysled_cleanup(ctx);
    sysled_cleanup(NULL);
    rm_tree(base);
}

int main(void)
{
    test_missing_sysfs_dir();
    test_empty_root_dir();
    test_discovery_and_classification();

    printf("All SysLED discovery and classification tests passed.\n");
    return 0;
}

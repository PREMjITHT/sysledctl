/* SPDX-License-Identifier: MIT */
/*
 * test_pattern.c - Mock-sysfs tests for SysLED predefined and custom patterns.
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

static void test_named_patterns(void)
{
    size_t count = 0;
    const sysled_named_pattern_t *patterns = sysled_named_patterns(&count);
    sysled_pattern_t pat = SYSLED_PAT_OFF;

    assert(patterns != NULL && count == 7);

    for (size_t i = 0; i < count; ++i) {
        assert(patterns[i].name != NULL && patterns[i].name[0] != '\0');
        assert(sysled_pattern_from_name(patterns[i].name, &pat) == SYSLED_OK);
        assert(pat.mode == patterns[i].pattern.mode);
        assert(pat.delay_on_ms == patterns[i].pattern.delay_on_ms);
        assert(pat.delay_off_ms == patterns[i].pattern.delay_off_ms);
    }

    assert(sysled_pattern_from_name("SLOW-BLINK", &pat) == SYSLED_OK);
    assert(pat.mode == SYSLED_PATTERN_TIMER && pat.delay_on_ms == 1000u && pat.delay_off_ms == 1000u);

    assert(sysled_pattern_from_name("Pulse", &pat) == SYSLED_OK);
    assert(pat.mode == SYSLED_PATTERN_TIMER && pat.delay_on_ms == 100u && pat.delay_off_ms == 900u);

    assert(sysled_pattern_from_name(NULL, &pat) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_pattern_from_name("", &pat) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_pattern_from_name("disco", &pat) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_pattern_from_name("pulse", NULL) == SYSLED_ERR_INVALID_ARG);
}

static void test_solo_patterns(const char *root)
{
    char solo_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;

    snprintf(solo_dir, sizeof(solo_dir), "%s/solo:status", root);
    make_dir(solo_dir);
    write_attr(solo_dir, "brightness", "0\n");
    write_attr(solo_dir, "max_brightness", "255\n");
    write_attr(solo_dir, "trigger", "[none] timer heartbeat\n");
    write_attr(solo_dir, "delay_on", "500\n");
    write_attr(solo_dir, "delay_off", "500\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);
    assert(sysled_open(ctx, "solo:status", &led) == SYSLED_OK);

    /* Predefined toggle from brightness=0 uses max_brightness (255) */
    assert(sysled_set_pattern(led, SYSLED_PAT_TOGGLE) == SYSLED_OK);
    assert_attr(solo_dir, "brightness", "255");
    assert_attr(solo_dir, "trigger", "timer");
    assert_attr(solo_dir, "delay_on", "500");
    assert_attr(solo_dir, "delay_off", "500");

    /* Custom pattern preserving dimmed brightness (128) via same sysled_set_pattern() */
    write_attr(solo_dir, "trigger", "none [timer] heartbeat\n");
    assert(sysled_set_brightness(led, 128) == SYSLED_OK);
    write_attr(solo_dir, "trigger", "[none] timer heartbeat\n");
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(250, 750)) == SYSLED_OK);
    assert_attr(solo_dir, "brightness", "128");
    assert_attr(solo_dir, "trigger", "timer");
    assert_attr(solo_dir, "delay_on", "250");
    assert_attr(solo_dir, "delay_off", "750");

    /* Solid preserves dimmed brightness and resets trigger to none */
    assert(sysled_set_pattern(led, SYSLED_PAT_SOLID) == SYSLED_OK);
    assert_attr(solo_dir, "trigger", "none");
    assert_attr(solo_dir, "brightness", "128");

    /* Heartbeat pattern */
    write_attr(solo_dir, "trigger", "[none] timer heartbeat\n");
    assert(sysled_set_pattern(led, SYSLED_PAT_HEARTBEAT) == SYSLED_OK);
    assert_attr(solo_dir, "brightness", "128");
    assert_attr(solo_dir, "trigger", "heartbeat");

    /* Off pattern */
    assert(sysled_set_pattern(led, SYSLED_PAT_OFF) == SYSLED_OK);
    assert_attr(solo_dir, "trigger", "none");
    assert_attr(solo_dir, "brightness", "0");

    sysled_close(led);
    sysled_cleanup(ctx);
}

static void test_rgb_patterns(const char *root)
{
    char rgb_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;

    snprintf(rgb_dir, sizeof(rgb_dir), "%s/rgb:indicator", root);
    make_dir(rgb_dir);
    write_attr(rgb_dir, "brightness", "0\n");
    write_attr(rgb_dir, "max_brightness", "255\n");
    write_attr(rgb_dir, "trigger", "[none] timer heartbeat\n");
    write_attr(rgb_dir, "delay_on", "500\n");
    write_attr(rgb_dir, "delay_off", "500\n");
    write_attr(rgb_dir, "multi_index", "red green blue\n");
    write_attr(rgb_dir, "multi_intensity", "0 0 0\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);
    assert(sysled_open(ctx, "rgb:indicator", &led) == SYSLED_OK);

    /* Fast-blink from all-zero channels lights all channels at max */
    assert(sysled_set_pattern(led, SYSLED_PAT_FAST_BLINK) == SYSLED_OK);
    assert_attr(rgb_dir, "brightness", "255");
    assert_attr(rgb_dir, "trigger", "timer");
    assert_attr(rgb_dir, "delay_on", "150");
    assert_attr(rgb_dir, "delay_off", "150");
    assert_attr(rgb_dir, "multi_intensity", "255 255 255");

    /* Colour + 50% brightness, then predefined pulse preserves both */
    assert(sysled_set_rgb(led, SYSLED_COLOR_AMBER) == SYSLED_OK);
    assert(sysled_set_brightness_percent(led, 50) == SYSLED_OK);
    write_attr(rgb_dir, "trigger", "[none] timer heartbeat\n");
    assert(sysled_set_pattern(led, SYSLED_PAT_PULSE) == SYSLED_OK);
    assert_attr(rgb_dir, "brightness", "128");
    assert_attr(rgb_dir, "trigger", "timer");
    assert_attr(rgb_dir, "delay_on", "100");
    assert_attr(rgb_dir, "delay_off", "900");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    /* Custom on/off pattern while [timer] is already active updates delays without rewriting trigger */
    write_attr(rgb_dir, "trigger", "none [timer] heartbeat\n");
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(300, 700)) == SYSLED_OK);
    assert_attr(rgb_dir, "brightness", "128");
    assert_attr(rgb_dir, "trigger", "none [timer] heartbeat\n");
    assert_attr(rgb_dir, "delay_on", "300");
    assert_attr(rgb_dir, "delay_off", "700");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    /* Heartbeat preserves colour and brightness */
    write_attr(rgb_dir, "trigger", "none [timer] heartbeat\n");
    assert(sysled_set_pattern(led, SYSLED_PAT_HEARTBEAT) == SYSLED_OK);
    assert_attr(rgb_dir, "brightness", "128");
    assert_attr(rgb_dir, "trigger", "heartbeat");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    /* Solid keeps colour and dimmed brightness */
    assert(sysled_set_pattern(led, SYSLED_PAT_SOLID) == SYSLED_OK);
    assert_attr(rgb_dir, "trigger", "none");
    assert_attr(rgb_dir, "brightness", "128");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    /* Off preserves multi_intensity and sets brightness=0 */
    assert(sysled_set_pattern(led, SYSLED_PAT_OFF) == SYSLED_OK);
    assert_attr(rgb_dir, "trigger", "none");
    assert_attr(rgb_dir, "brightness", "0");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    sysled_close(led);
    sysled_cleanup(ctx);
}

static void test_pattern_errors(const char *root)
{
    char notrig_dir[320];
    char limited_dir[320];
    char empty_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;

    /* Solo LED without trigger attribute */
    snprintf(notrig_dir, sizeof(notrig_dir), "%s/solo:notrig", root);
    make_dir(notrig_dir);
    write_attr(notrig_dir, "brightness", "0");
    write_attr(notrig_dir, "max_brightness", "1");

    /* Solo LED whose kernel only supports "none" trigger */
    snprintf(limited_dir, sizeof(limited_dir), "%s/solo:limited", root);
    make_dir(limited_dir);
    write_attr(limited_dir, "brightness", "0");
    write_attr(limited_dir, "max_brightness", "1");
    write_attr(limited_dir, "trigger", "[none] kbd-scrolllock\n");

    /* Empty LED */
    snprintf(empty_dir, sizeof(empty_dir), "%s/empty:led", root);
    make_dir(empty_dir);

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* Missing trigger attribute */
    assert(sysled_open(ctx, "solo:notrig", &led) == SYSLED_OK);
    assert(sysled_set_pattern(led, SYSLED_PAT_TOGGLE) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(200, 200)) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_pattern(led, SYSLED_PAT_HEARTBEAT) == SYSLED_ERR_UNSUPPORTED);
    /* Solid & off still work without trigger attribute */
    assert(sysled_set_pattern(led, SYSLED_PAT_SOLID) == SYSLED_OK);
    assert_attr(notrig_dir, "brightness", "1");
    assert(sysled_set_pattern(led, SYSLED_PAT_OFF) == SYSLED_OK);
    assert_attr(notrig_dir, "brightness", "0");
    sysled_close(led);

    /* Unavailable kernel triggers & invalid custom timings */
    assert(sysled_open(ctx, "solo:limited", &led) == SYSLED_OK);
    assert(sysled_set_pattern(led, SYSLED_PAT_SLOW_BLINK) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(200, 800)) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_pattern(led, SYSLED_PAT_HEARTBEAT) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(0, 0)) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(0, 500)) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_set_pattern(led, SYSLED_PAT_CUSTOM(500, 0)) == SYSLED_ERR_INVALID_ARG);
    sysled_close(led);

    /* Unknown/empty LED */
    assert(sysled_open(ctx, "empty:led", &led) == SYSLED_OK);
    assert(sysled_set_pattern(led, SYSLED_PAT_SOLID) == SYSLED_ERR_UNSUPPORTED);
    assert(sysled_set_pattern(led, SYSLED_PAT_TOGGLE) == SYSLED_ERR_UNSUPPORTED);
    sysled_close(led);

    /* NULL args */
    assert(sysled_set_pattern(NULL, SYSLED_PAT_TOGGLE) == SYSLED_ERR_INVALID_ARG);
    assert(sysled_apply(NULL, NULL) == SYSLED_ERR_INVALID_ARG);

    sysled_cleanup(ctx);
}

static void test_combined_apply(const char *root)
{
    char rgb_dir[320];
    char solo_dir[320];
    sysled_ctx_t *ctx = NULL;
    sysled_t *led = NULL;
    sysled_config_t cfg;

    snprintf(rgb_dir, sizeof(rgb_dir), "%s/rgb:apply", root);
    make_dir(rgb_dir);
    write_attr(rgb_dir, "brightness", "0\n");
    write_attr(rgb_dir, "max_brightness", "255\n");
    write_attr(rgb_dir, "trigger", "[none] timer heartbeat\n");
    write_attr(rgb_dir, "delay_on", "500\n");
    write_attr(rgb_dir, "delay_off", "500\n");
    write_attr(rgb_dir, "multi_index", "red green blue\n");
    write_attr(rgb_dir, "multi_intensity", "0 0 0\n");

    snprintf(solo_dir, sizeof(solo_dir), "%s/solo:apply", root);
    make_dir(solo_dir);
    write_attr(solo_dir, "brightness", "0\n");
    write_attr(solo_dir, "max_brightness", "255\n");
    write_attr(solo_dir, "trigger", "[none] timer heartbeat\n");
    write_attr(solo_dir, "delay_on", "500\n");
    write_attr(solo_dir, "delay_off", "500\n");

    assert(sysled_init(&ctx) == SYSLED_OK);
    assert(sysled_ctx_set_root(ctx, root) == SYSLED_OK);

    /* Combined: -p heartbeat -c red -b 50% (scales multi_intensity for heartbeat) */
    assert(sysled_open(ctx, "rgb:apply", &led) == SYSLED_OK);
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_HEARTBEAT;
    cfg.has_rgb = true;
    cfg.rgb = SYSLED_COLOR_RED;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 50;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "128 0 0");
    assert_attr(rgb_dir, "brightness", "128");
    assert_attr(rgb_dir, "trigger", "heartbeat");

    /* Combined: -p heartbeat -c blue -b 10% */
    write_attr(rgb_dir, "trigger", "[none] timer heartbeat\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_HEARTBEAT;
    cfg.has_rgb = true;
    cfg.rgb = SYSLED_COLOR_BLUE;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 10;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "0 0 26");
    assert_attr(rgb_dir, "brightness", "26");
    assert_attr(rgb_dir, "trigger", "heartbeat");

    /* Combined: -p 250 750 -c amber -b 200 */
    write_attr(rgb_dir, "trigger", "[none] timer heartbeat\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_CUSTOM(250, 750);
    cfg.has_rgb = true;
    cfg.rgb = SYSLED_COLOR_AMBER;
    cfg.has_brightness = true;
    cfg.brightness = 200;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");
    assert_attr(rgb_dir, "brightness", "200");
    assert_attr(rgb_dir, "trigger", "timer");
    assert_attr(rgb_dir, "delay_on", "250");
    assert_attr(rgb_dir, "delay_off", "750");

    /* Combined: -p pulse -b 50% while [timer] is already active updates brightness without bouncing trigger */
    write_attr(rgb_dir, "trigger", "none [timer] heartbeat\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_PULSE;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 50;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(rgb_dir, "brightness", "128");
    assert_attr(rgb_dir, "trigger", "none [timer] heartbeat\n");
    assert_attr(rgb_dir, "delay_on", "100");
    assert_attr(rgb_dir, "delay_off", "900");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    /* Combined: -p pulse -b 0% turns LED off instead of snapping to max */
    write_attr(rgb_dir, "trigger", "none [timer] heartbeat\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_PULSE;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 0;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(rgb_dir, "trigger", "none");
    assert_attr(rgb_dir, "brightness", "0");
    assert_attr(rgb_dir, "multi_intensity", "255 191 0");

    /* Combined: -p heartbeat -b 10% without -c scales existing multi_intensity */
    write_attr(rgb_dir, "trigger", "[none] timer heartbeat\n");
    write_attr(rgb_dir, "multi_intensity", "0 0 255\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_HEARTBEAT;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 10;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(rgb_dir, "multi_intensity", "0 0 26");
    assert_attr(rgb_dir, "brightness", "26");
    assert_attr(rgb_dir, "trigger", "heartbeat");

    /* Conflicting / empty configs rejected without mutating sysfs */
    memset(&cfg, 0, sizeof(cfg));
    assert(sysled_apply(led, &cfg) == SYSLED_ERR_INVALID_ARG);
    cfg.has_brightness = true;
    cfg.brightness = 100;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 50;
    assert(sysled_apply(led, &cfg) == SYSLED_ERR_INVALID_ARG);

    memset(&cfg, 0, sizeof(cfg));
    cfg.has_state = true;
    cfg.state = true;
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_PULSE;
    assert(sysled_apply(led, &cfg) == SYSLED_ERR_INVALID_ARG);
    sysled_close(led);

    /* Solo combined: -p fast-blink -b 50% */
    assert(sysled_open(ctx, "solo:apply", &led) == SYSLED_OK);
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_pattern = true;
    cfg.pattern = SYSLED_PAT_FAST_BLINK;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 50;
    assert(sysled_apply(led, &cfg) == SYSLED_OK);
    assert_attr(solo_dir, "brightness", "128");
    assert_attr(solo_dir, "trigger", "timer");
    assert_attr(solo_dir, "delay_on", "150");
    assert_attr(solo_dir, "delay_off", "150");

    /* Solo rejects RGB in combined config */
    memset(&cfg, 0, sizeof(cfg));
    cfg.has_rgb = true;
    cfg.rgb = SYSLED_COLOR_RED;
    cfg.has_brightness_pct = true;
    cfg.brightness_pct = 50;
    assert(sysled_apply(led, &cfg) == SYSLED_ERR_UNSUPPORTED);
    sysled_close(led);

    sysled_cleanup(ctx);
}

static void test_version(void)
{
    const char *ver = sysled_version();
    assert(ver != NULL);
    assert(strcmp(ver, "0.1.0") == 0);
    assert(SYSLED_VERSION_MAJOR == 0);
    assert(SYSLED_VERSION_MINOR == 1);
    assert(SYSLED_VERSION_PATCH == 0);
}

int main(void)
{
    char tmpl[] = "/tmp/sysled_pattern_XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root != NULL);

    test_version();
    test_named_patterns();
    test_solo_patterns(root);
    test_rgb_patterns(root);
    test_pattern_errors(root);
    test_combined_apply(root);

    rm_tree(root);
    printf("All SysLED pattern tests passed.\n");
    return 0;
}

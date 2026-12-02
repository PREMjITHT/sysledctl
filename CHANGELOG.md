# Changelog

All notable changes to `sysledctl` (`libsysled` + `sysledctl`) are documented here.

## [0.1.0] - 2026-12-02

Initial public release of `libsysled` (generic Linux `/sys/class/leds` C11 library) and `sysledctl` CLI tool.

### Added
- **Library Foundation (`libsysled`)**:
  - Opaque context (`sysled_ctx_t`) and device handle (`sysled_t`) lifecycle (`sysled_init`, `sysled_cleanup`, `sysled_open`, `sysled_close`, `sysled_get_info`).
  - Dynamic LED discovery under `/sys/class/leds/` (`sysled_discover`, `sysled_list_free`) with symlink support and hotplug disappearance handling.
  - Attribute-based LED classification (`single`, `rgb`, `multicolor`, `unknown`) with capability flags (`SYSLED_CAP_*`) and strict `multi_index` / `multi_intensity` validation.
- **LED Control**:
  - Uniform ON/OFF and state readback for single-channel and multicolour LEDs (`sysled_set_state`, `sysled_get_state`, `sysled_on`, `sysled_off`), preserving multicolour channel values across `off` → `on`.
  - Raw (`0..max_brightness`) and percentage (`0..100%`) brightness control (`sysled_set_brightness`, `sysled_get_brightness`, `sysled_set_brightness_percent`, `sysled_get_brightness_percent`).
  - Generic N-channel multicolour control (`sysled_set_channels`, `sysled_get_channels`).
  - Hardware-independent 8-bit RGB colour control (`sysled_set_rgb`, `sysled_get_rgb`) auto-scaled to device `max_brightness`, with predefined `SYSLED_COLOR_*` constants and case-insensitive name lookup (`sysled_rgb_from_name`, `sysled_named_colors`).
  - Kernel-backed predefined and custom patterns (`sysled_set_pattern`, `SYSLED_PAT_*`, `SYSLED_PAT_CUSTOM`, `sysled_pattern_from_name`, `sysled_named_patterns`) for both single-channel and multicolour LEDs.
  - Combined multi-option configuration (`sysled_config_t`, `sysled_apply`) with up-front validation, hardware-safe write ordering, and brightness scaling for multicolour `heartbeat`.
- **CLI Tool (`sysledctl`)**:
  - LED-first command interface with short flags (`-l`, `-c`, `-p`, `-s`, `-b`, `-r`, `-C`) and composable options in any order.
- **Build & Packaging**:
  - Meson build system (`meson.build`, `meson_options.txt`) producing versioned `libsysled` (`0.1.0`, `soversion: 0`), `sysled.pc` (`pkg-config`), `sysledctl`, and 5 mock-sysfs unit test suites.

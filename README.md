# SysLED (`libsysled` + `sysledctl`)

Lightweight, generic Linux userspace LED class library (`libsysled`) and CLI tool (`sysledctl`) in C.

## Features

- Library foundation (`sysled_init`, `sysled_cleanup`, error/type helpers)
- Dynamic LED discovery from `/sys/class/leds/` (`sysled_discover`, `sysled_list_free`)
- LED classification from standard Linux LED class sysfs attributes (`brightness`, `max_brightness`, `trigger`, `multi_index`, `multi_intensity`)
- Uniform ON/OFF and state control for single-channel and multicolour LEDs (`sysled_open`, `sysled_close`, `sysled_get_info`, `sysled_set_state`, `sysled_get_state`, `sysled_on`, `sysled_off`)
- Raw and percentage brightness control (`sysled_set_brightness`, `sysled_get_brightness`, `sysled_set_brightness_percent`, `sysled_get_brightness_percent`)
- Raw N-channel multicolour control (`sysled_set_channels`, `sysled_get_channels`)
- Hardware-independent 8-bit RGB control auto-scaled to device `max_brightness` (`sysled_set_rgb`, `sysled_get_rgb`, `SYSLED_COLOR_*`, `sysled_rgb_from_name`, `sysled_named_colors`)
- Kernel-backed blinking, predefined patterns, and trigger inspection for solo and multicolour LEDs (`sysled_set_pattern`, `sysled_blink`, `SYSLED_PAT_*`, `sysled_pattern_from_name`, `sysled_named_patterns`, `sysled_get_trigger`)
- `sysledctl` CLI tool with LED-first commands

## Project Structure

```text
include/
└── sysled/
    └── sysled.h               # Public API header
src/
├── internal.h                 # Shared private internal header
├── sysfs.c                    # Shared path, parsing & sysfs I/O helpers
├── sysled.c                   # Public API entry points & lifecycle
├── discovery/
│   ├── discover.c             # Sysfs enumeration
│   └── classify.c             # Attribute-based classification
└── control/
    ├── brightness.c           # Raw/% brightness & single-channel state
    ├── multicolor.c           # N-channel, auto-scaled RGB, named colours & state
    └── pattern.c              # Blinking, predefined patterns & trigger inspection
tools/
└── sysledctl/
    └── sysledctl.c            # CLI tool (uses public sysled/sysled.h only)
tests/
├── test_discovery.c
├── test_solo.c
├── test_brightness.c
├── test_multicolor.c
└── test_pattern.c
```

## Build & Test

```sh
make all      # Build libsysled (.a/.so) and build/bin/sysledctl
make lib      # Build only libsysled
make cli      # Build only build/bin/sysledctl
make test     # Run mock-sysfs library unit tests
```

## CLI Usage

```sh
./build/bin/sysledctl list
./build/bin/sysledctl colors
./build/bin/sysledctl patterns
./build/bin/sysledctl <led> on [-b <value|pct%>]
./build/bin/sysledctl <led> off
./build/bin/sysledctl <led> status
./build/bin/sysledctl <led> brightness [<value|pct%>]
./build/bin/sysledctl <led> -b [<value|pct%>]
./build/bin/sysledctl <led> rgb [<r> <g> <b> | <name>] [-b <value|pct%>]
./build/bin/sysledctl <led> color <name> [-b <value|pct%>]
./build/bin/sysledctl <led> channels [<v1> <v2> ...]
./build/bin/sysledctl <led> pattern <name>
./build/bin/sysledctl <led> blink <on_ms> <off_ms>
```

## License

MIT License — see [LICENSE](LICENSE).

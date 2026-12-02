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
- Kernel-backed predefined and custom patterns for solo and multicolour LEDs (`sysled_set_pattern`, `SYSLED_PAT_*`, `SYSLED_PAT_CUSTOM`, `sysled_pattern_from_name`, `sysled_named_patterns`)
- Combined multi-option configuration applied in hardware-safe order (`sysled_config_t`, `sysled_apply`)
- `sysledctl` CLI tool with composable LED-first commands and short flags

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
    └── pattern.c              # Predefined & custom patterns (kernel-driven)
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
./build/bin/sysledctl -l, list                                         # List available LEDs
./build/bin/sysledctl -c, colors                                       # List predefined colours
./build/bin/sysledctl -p, patterns                                     # List predefined patterns
./build/bin/sysledctl <led> on [-b <value|%>]                          # Turn LED on
./build/bin/sysledctl <led> off                                        # Turn LED off
./build/bin/sysledctl <led> -s, status                                 # Show LED status
./build/bin/sysledctl <led> -b, brightness [<value|%>]                 # Get or set brightness
./build/bin/sysledctl <led> -r, rgb [<r g b | name>] [-b <value|%>]    # Get or set RGB (0-255)
./build/bin/sysledctl <led> -c, color <name> [-b <value|%>]            # Set predefined colour
./build/bin/sysledctl <led> -C, channels [<v1 v2 ...>]                 # Get or set raw channels
./build/bin/sysledctl <led> -p, pattern <name | on_ms off_ms>          # Set predefined/custom pattern
```

## Examples

```sh
# Discover LEDs, predefined colours, and predefined patterns
./build/bin/sysledctl list
./build/bin/sysledctl colors
./build/bin/sysledctl patterns

# Single-channel (solo) LED control
sudo ./build/bin/sysledctl status:green on
sudo ./build/bin/sysledctl status:green on -b 50%
sudo ./build/bin/sysledctl status:green -b 128
./build/bin/sysledctl status:green brightness
./build/bin/sysledctl status:green status
sudo ./build/bin/sysledctl status:green off

# RGB & multicolour LED control
sudo ./build/bin/sysledctl rgb:indicator color amber
sudo ./build/bin/sysledctl rgb:indicator color cyan -b 50%
sudo ./build/bin/sysledctl rgb:indicator rgb 255 128 0
sudo ./build/bin/sysledctl rgb:indicator rgb 255 128 0 -b 75%
./build/bin/sysledctl rgb:indicator rgb
sudo ./build/bin/sysledctl rgb:indicator channels 100 150 200 50
./build/bin/sysledctl rgb:indicator channels

# Predefined & custom patterns (works for both solo and RGB LEDs)
sudo ./build/bin/sysledctl status:green -p slow-blink
sudo ./build/bin/sysledctl status:green -p 250 750 -b 50%
sudo ./build/bin/sysledctl rgb:indicator -p heartbeat -c red -b 50%
sudo ./build/bin/sysledctl rgb:indicator -c amber -p 300 700 -b 75%
sudo ./build/bin/sysledctl rgb:indicator -p solid
sudo ./build/bin/sysledctl rgb:indicator off
```

## License

MIT License — see [LICENSE](LICENSE).

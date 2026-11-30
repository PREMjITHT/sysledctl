# SysLED (`libsysled` + `sysledctl`)

Lightweight, generic Linux userspace LED class library (`libsysled`) and CLI tool (`sysledctl`) in C.

## Features

- Library foundation (`sysled_init`, `sysled_cleanup`, error/type helpers)
- Dynamic LED discovery from `/sys/class/leds/` (`sysled_discover`, `sysled_list_free`)
- LED classification from standard Linux LED class sysfs attributes (`brightness`, `max_brightness`, `trigger`, `multi_index`, `multi_intensity`)
- Solo (single-channel) LED ON/OFF control (`sysled_open`, `sysled_close`, `sysled_get_info`, `sysled_on`, `sysled_off`, `sysled_set_state`, `sysled_get_state`)
- Raw and percentage brightness control (`sysled_set_brightness`, `sysled_get_brightness`, `sysled_set_brightness_percent`, `sysled_get_brightness_percent`)
- Generic N-channel and order-independent RGB multicolour LED control (`sysled_set_channels`, `sysled_get_channels`, `sysled_set_rgb`, `sysled_get_rgb`, plus multicolour `sysled_off`)
- `sysledctl` CLI tool with LED-first commands

## Project Structure

```text
include/
└── sysled/
    └── sysled.h               # Public API header
src/
├── sysled.c                   # Public API entry points & lifecycle
├── discovery/
│   ├── discovery_internal.h   # Private discovery header
│   ├── discover.c             # Sysfs enumeration
│   └── classify.c             # Attribute-based classification
└── control/
    ├── control_internal.h     # Private control header
    ├── brightness.c           # Raw & percentage brightness + shared sysfs I/O
    ├── solo.c                 # Solo (single-channel) ON/OFF control
    └── multicolor.c           # N-channel & RGB multicolour control
tools/
└── sysledctl/
    └── sysledctl.c            # CLI tool (uses public sysled/sysled.h only)
tests/
├── test_discovery.c
├── test_solo.c
├── test_brightness.c
└── test_multicolor.c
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
./build/bin/sysledctl <led> on [-b <value|pct%>]
./build/bin/sysledctl <led> off
./build/bin/sysledctl <led> status
./build/bin/sysledctl <led> brightness [<value|pct%>]
./build/bin/sysledctl <led> -b [<value|pct%>]
./build/bin/sysledctl <led> rgb [<r> <g> <b> [-b <value|pct%>]]
./build/bin/sysledctl <led> channels [<v1> <v2> ...]
```

## License

MIT License — see [LICENSE](LICENSE).

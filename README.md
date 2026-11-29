# SysLED

Lightweight, generic Linux userspace LED class library in C.

## Features

- Library foundation (`sysled_init`, `sysled_cleanup`, error/type helpers)
- Dynamic LED discovery from `/sys/class/leds/` (`sysled_discover`, `sysled_list_free`)
- LED classification based on standard Linux LED class sysfs attributes (`brightness`, `max_brightness`, `trigger`, `multi_index`, `multi_intensity`)
- Solo (single-channel) LED ON/OFF control (`sysled_open`, `sysled_close`, `sysled_get_info`, `sysled_on`, `sysled_off`, `sysled_set_state`, `sysled_get_state`)
- Mock-sysfs tests for discovery, classification, and solo LED control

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
    └── solo.c                 # Solo (single-channel) ON/OFF control
tests/
├── test_discovery.c
└── test_solo.c
```

## Build & Test

```sh
make all
make test
```

## License

MIT License — see [LICENSE](LICENSE).

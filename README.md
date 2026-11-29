# SysLED

Lightweight, generic Linux userspace LED class library in C.

## Current Scope (Phase 1)

- Library foundation (`sysled_init`, `sysled_cleanup`, error/type helpers)
- Dynamic LED discovery from `/sys/class/leds/`
- LED classification based on standard Linux LED class sysfs attributes (`brightness`, `max_brightness`, `trigger`, `multi_index`, `multi_intensity`)
- Mock-sysfs tests for discovery and classification

## Project Structure

```text
include/
└── sysled/
    └── sysled.h               # Public API header
src/
├── sysled.c
└── discovery/
    ├── discovery_internal.h   # Private internal header
    ├── discover.c
    └── classify.c
tests/
└── test_discovery.c
```

## Build & Test

```sh
make all
make test
```

## License

MIT License — see [LICENSE](LICENSE).

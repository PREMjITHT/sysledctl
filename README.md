# SysLED (`libsysled` + `sysledctl`)

Lightweight Linux userspace LED class library (`libsysled`) and CLI (`sysledctl`) in C11 for controlling single-channel and multicolour/RGB LEDs via `/sys/class/leds`.

## Features

- Dynamic LED discovery & classification (`single`, `rgb`, `multicolor`)
- Uniform ON/OFF state, raw/percentage brightness, N-channel & auto-scaled RGB colours
- Predefined & custom kernel-driven patterns (`solid`, `off`, `toggle`, `slow-blink`, `fast-blink`, `pulse`, `heartbeat`, `<on_ms> <off_ms>`)
- Combined multi-option apply (`sysled_apply()`) in hardware-safe order

## Build, Test & Install (Meson)

```sh
meson setup build
meson compile -C build
meson test -C build
sudo meson install -C build
```

Yocto recipes can inherit directly: `inherit meson pkgconfig` (use `-Dbuild_tests=false` if skipping tests).

## CLI Usage

```sh
sysledctl -l, list                                         # List available LEDs
sysledctl -c, colors                                       # List predefined colours
sysledctl -p, patterns                                     # List predefined patterns
sysledctl <led> on [-b <value|%>]                          # Turn LED on
sysledctl <led> off                                        # Turn LED off
sysledctl <led> -s, status                                 # Show LED status
sysledctl <led> -b, brightness [<value|%>]                 # Get or set brightness
sysledctl <led> -r, rgb [<r g b | name>] [-b <value|%>]    # Get or set RGB (0-255)
sysledctl <led> -c, color <name> [-b <value|%>]            # Set predefined colour
sysledctl <led> -C, channels [<v1 v2 ...>]                 # Get or set raw channels
sysledctl <led> -p, pattern <name | on_ms off_ms>          # Set predefined/custom pattern
```

## Examples

```sh
sysledctl -l
sudo sysledctl yellow on -b 50%
sudo sysledctl yellow -p 250 750
sudo sysledctl rgb:indicator -p heartbeat -c red -b 50%
sudo sysledctl rgb:indicator off
```

## License

MIT License — see [LICENSE](LICENSE).

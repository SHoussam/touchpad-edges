# touchpad-edges

A zero-fork, sub-millisecond native C daemon for Linux (Wayland / Hyprland / Omarchy) that turns the edges and top corners of an I2C Precision Touchpad into smooth, dynamic **0–100% Volume & Brightness sliders** and instant **Media Play/Pause & Mute** hot corners — without moving the cursor, triggering accidental clicks, or breaking multi-finger gestures.

---

## Surface Map & Controls

Designed around the `ELAN0524:00 04F3:3215` Precision Touchpad (`123.0 × 74.7 mm`, `3864 × 2347` grid, ~798 DPI, 5-finger multitouch):

```text
+---------------+-----------------------------------+---------------+
|  TOP-LEFT     |                                   |  TOP-RIGHT    |
|  Tap: Play/   |                                   |  Tap: Mute    |
|       Pause   |                                   |       Toggle  |
+ - - - - - - - +          NORMAL TOUCHPAD          + - - - - - - - +
|  LEFT EDGE    |                                   |  RIGHT EDGE   |
|  (~17 mm)     |   1–5 finger cursor, clicks,      |  (~17 mm)     |
|               |   scrolling, swipes & pinches     |               |
|  Slide 1–100% |   pass through unchanged          |  Slide 0–100% |
|  Brightness   |                                   |  Volume       |
+---------------+-----------------------------------+---------------+
```

| Control | Zone | Behavior |
|---|---|---|
| **Right edge slide** | Right ~17.2 mm strip (full height) | Dynamic **0–100% Volume** mapped directly to vertical rail height (~6 mm top/bottom margins) |
| **Left edge slide** | Left ~17.2 mm strip (full height) | Dynamic **1–100% Brightness** mapped directly to vertical rail height (floors at 1% so the screen never blacks out) |
| **Top-Left quick tap** | Top-left ~21.5 × 20.2 mm | Instant **Media Play / Pause** |
| **Top-Right quick tap** | Top-right ~21.5 × 20.2 mm | Instant **Audio Mute Toggle** |

### Built-In Escape Hatches
- **Move inward horizontally** from an edge → seamlessly switches to normal cursor movement.
- **Place a 2nd finger** or **click physically** → immediately flushes buffered events to normal passthrough so multi-finger gestures and clicks never feel blocked.
- **Start in the center** and drag across an edge → stays in normal passthrough until all fingers lift.
- **Daemon stopped or crashed** → Linux kernel immediately releases `EVIOCGRAB` and restores direct physical touchpad input.

---

## Architecture & Performance

Instead of shelling out to `wpctl`, `brightnessctl`, or `omarchy-osd` on every touch frame, `touchpad-edges` spawns **zero subprocesses** and talks directly over persistent in-process sockets:

| Subsystem | Implementation | Typical Latency |
|---|---|---|
| **Input Intercept & Clone** | `evdev` (`EVIOCGRAB`) + 1:1 `/dev/uinput` (`BUS_VIRTUAL`) passthrough with MT Type B state resync | ~5 µs |
| **Volume & Mute** | Persistent `libpulse` (`pa_threaded_mainloop`) connection to PipeWire-Pulse | ~0.2 ms |
| **Display Brightness** | Persistent `sd-bus` (`NO_REPLY_EXPECTED`) calls to `org.freedesktop.login1.Session.SetBrightness` | ~0.4 ms |
| **OSD & Play/Pause** | Direct `AF_UNIX` socket IPC to `$XDG_RUNTIME_DIR/omarchy-shell-*.sock` (5 ms hard timeout) | ~0.76 ms |

### Memory Safety & Live Benchmarks (2h 42m Soak)

- **Zero `malloc()` calls** in our code — all event buffers and MT slot state live in fixed stack/static structs.
- **Zero-leak library ownership**: every `pa_operation *` and `sd_bus_message *` is immediately `unref`'d; `SetBrightness` sets `NO_REPLY_EXPECTED` so zero D-Bus replies accumulate; every `open`/`socket`/`opendir`/`fopen` is paired with `close`/`closedir`/`fclose`.
- **0.0% idle CPU**: sleeps in kernel `poll()` across the touchpad and D-Bus file descriptors until touched.

Measured directly on the live `systemd --user` service (`touchpad-edges.service`) after **2 hours 42 minutes** of active desktop use:

| Metric | Measured Value | Notes |
|---|---|---|
| **Uptime** | `2h 42m` | Continuous desktop session |
| **Cumulative CPU Time** | **`1.07 s`** (`~0.01%` avg) | `0.34 s` user + `0.73 s` kernel across 2h 42m (`0.0%` idle) |
| **Cgroup Throttling** | `0` periods (`0 µs`) | Zero kernel CFS stalls |
| **Cgroup Memory** | **`848 KB`** (`3.5 MB` peak) | Steady-state footprint under `MemoryMax=48M` guardrail |
| **Private Anonymous RSS** | **`632 KB`** | Flat heap + stack (`RssAnon` in `/proc/$PID/status`) |
| **Open File Descriptors** | **`11`** (constant) | Identical to startup — zero FD leaks |
| **Static & Runtime Checks** | `0` warnings / `0` leaks | GCC `-fanalyzer` + 40,000-frame ASan/LSan/UBSan stress test |

---

## Project Layout

```text
touchpad-edges/
├── config.h                         # Tunable device IDs, zone fractions, thresholds, timeouts
├── Makefile                         # Build, static analysis, ASan/UBSan tests, install
├── src/
│   ├── main.c                       # CLI (--debug, --test), signals, poll() event loop
│   ├── gesture.c / gesture.h        # Pure zero-I/O MT Type B edge-slider & hot-corner engine
│   ├── evdev_uinput.c / .h          # Physical touchpad discovery & 1:1 uinput clone
│   ├── audio.c / audio.h            # Persistent libpulse volume & mute controller
│   ├── brightness.c / .h            # Persistent sd-bus NO_REPLY_EXPECTED backlight controller
│   └── osd.c / osd.h                # Direct AF_UNIX Omarchy shell IPC
├── tests/
│   └── test_gesture.c               # 10 unit/regression tests + 40,000-frame fuzz stress test
├── systemd/
│   └── touchpad-edges.service       # User systemd service (MemoryHigh=32M, MemoryMax=48M)
└── udev/
    └── 70-elan-touchpad-edges.rules # Targeted uaccess ACL (touchpad only, never keyboards)
```

---

## Requirements

- Linux with `uinput` kernel module and `systemd-logind`
- PipeWire (`pipewire-pulse`) + `libpulse` headers
- `libsystemd` (`sd-bus`) headers
- `gcc`, `make`, `pkg-config`
- *(Optional)* Omarchy shell (`omarchy-shell-*.sock`) for on-screen OSD bars and media Play/Pause IPC

---

## Build, Verify & Install

```bash
make analyze   # GCC -fanalyzer + -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion
make test      # 10 unit/regression tests + 40,000-frame stress test under ASan + UBSan
make install   # Installs ~/.local/bin/touchpad-edges and ~/.config/systemd/user/touchpad-edges.service
```

### One-Time udev Permission Setup

The included rule is numbered **`70-`** (before systemd's `73-seat-late.rules`) so `uaccess` applies automatically without adding your user to the `input` group (keeping keyboards protected). It also tags the `BUS_VIRTUAL` clone as `ID_INPUT_TOUCHPAD_INTEGRATION="internal"` so `libinput` preserves `disable_while_typing`:

```bash
sudo cp udev/70-elan-touchpad-edges.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=input
systemctl --user enable --now touchpad-edges.service
```

> **Note for Hyprland device-scoped bindings**: When `touchpad-edges` creates its virtual clone, Hyprland may register it with a `-1` suffix (e.g., `elan0524:00-04f3:3215-touchpad-1`). Include both names in any device-scoped Hyprland binds.

---

## Configuration & Tuning

All geometry, sensitivity, and safety bounds live in [config.h](config.h):

| Constant | Default | Description |
|---|---|---|
| `TP_TARGET_VENDOR` / `TP_TARGET_PRODUCT` | `0x04f3` / `0x3215` | Physical I2C touchpad USB/HID IDs |
| `TP_BACKLIGHT_DEV` | `"intel_backlight"` | Backlight device under `/sys/class/backlight/` |
| `TP_SIDE_EDGE_FRAC` | `0.140` (~17.2 mm) | Left/right slider strip width fraction |
| `TP_CORNER_X_FRAC` / `TP_CORNER_Y_FRAC` | `0.175` / `0.270` | Top hot-corner width/height fractions |
| `TP_RAIL_MARGIN_FRAC` | `0.080` (~6.0 mm) | Top/bottom bezel margin for 0% and 100% |
| `TP_SLIDE_START_Y` | `65` (~2.1 mm) | Vertical travel needed to lock into a slider |
| `TP_EMA_ALPHA` | `0.48` | Exponential smoothing factor (lower = smoother, higher = snappier) |

After editing `config.h`, rebuild and restart:

```bash
make install && systemctl --user restart touchpad-edges.service
```

---

## Diagnostics & Troubleshooting

```bash
# Read-only live sensor monitor (does NOT grab the touchpad)
touchpad-edges --test

# Foreground verbose action logging (stop the service first)
systemctl --user stop touchpad-edges.service
touchpad-edges --debug

# Inspect live service status, RAM, and logs
systemctl --user status touchpad-edges.service
journalctl --user -u touchpad-edges.service -n 30 --no-pager
```

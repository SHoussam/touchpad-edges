# touchpad-edges

Zero-fork, sub-millisecond native C daemon for Linux / Hyprland (Omarchy) that adds smooth dynamic 0–100% edge sliders and hot-corner taps to an I2C ELAN Precision Touchpad (`ELAN0524:00 04F3:3215`) without moving the cursor or breaking normal 1–5 finger gestures.

## Controls

| Gesture | Zone | Action |
|---|---|---|
| **Right edge** slide | Right ~17 mm (full height) | Dynamic **Volume (0–100%)** via persistent `libpulse` |
| **Left edge** slide | Left ~17 mm (full height) | Dynamic **Brightness (1–100%)** via persistent `sd-bus` (`logind`) |
| **Top-Left** quick tap | Top-left ~21 × 20 mm | **Media Play / Pause** via direct Omarchy IPC socket |
| **Top-Right** quick tap | Top-right ~21 × 20 mm | **Mute toggle** via `libpulse` + Omarchy OSD |

- **Zero subprocesses spawned**: talks directly to PipeWire (`libpulse`), `systemd-logind` (`sd-bus` with `NO_REPLY_EXPECTED`), and `omarchy-shell-*.sock` (`AF_UNIX`).
- **Zero cursor jitter & zero accidental clicks**: grabs the physical I2C touchpad via `EVIOCGRAB` and clones it 1:1 via `/dev/uinput` (`BUS_VIRTUAL`), forwarding normal touches, multi-finger gestures, and inward edge escapes seamlessly.
- **Minimal footprint**: ~1.1 MB RSS, 0.0% idle CPU (`poll()`), zero heap allocations in the gesture loop, verified under GCC `-fanalyzer` and AddressSanitizer + UBSan.

## Project Layout

```text
touchpad-edges/
├── config.h                     # Tunable zone fractions, margins, thresholds, timeouts
├── Makefile                     # Build, static analysis, ASan/UBSan tests, install
├── src/
│   ├── main.c                   # CLI (--debug, --test), signals, poll() event loop
│   ├── gesture.c / gesture.h    # Pure zero-I/O MT Type B state machine
│   ├── evdev_uinput.c / .h      # Physical touchpad discovery & 1:1 uinput clone
│   ├── audio.c / audio.h        # Persistent libpulse volume & mute controller
│   ├── brightness.c / .h        # Persistent sd-bus NO_REPLY_EXPECTED backlight controller
│   └── osd.c / osd.h            # Direct AF_UNIX Omarchy shell IPC
├── tests/
│   └── test_gesture.c           # Unit + 40,000-frame fuzz stress suite
├── systemd/
│   └── touchpad-edges.service   # User systemd service
└── udev/
    └── 70-elan-touchpad-edges.rules
```

## Build, Verify & Install

```bash
make analyze   # GCC -fanalyzer + strict warnings (-Werror -Wpedantic -Wconversion)
make test      # Unit + 40,000-frame stress test under ASan + UBSan
make install   # Installs binary to ~/.local/bin and systemd user unit
```

### One-Time udev Setup

Grants `uaccess` only to the physical ELAN touchpad (never keyboards) and marks the virtual passthrough device as internal so `libinput` preserves disable-while-typing:

```bash
sudo cp udev/70-elan-touchpad-edges.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=input
systemctl --user enable --now touchpad-edges.service
```

### Hardware Test / Debug Mode

```bash
touchpad-edges --test    # Read-only live sensor monitor (fingers, Hz, zones, rail %)
touchpad-edges --debug   # Verbose action logging
```

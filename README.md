<p align="center">
  <img src="assets/logo.svg" alt="Touchpad Edges Logo" width="88" height="88" />
</p>

<h1 align="center">touchpad-edges</h1>

<p align="center">
  <a href="https://github.com/SHoussam/touchpad-edges/actions/workflows/ci.yml"><img src="https://github.com/SHoussam/touchpad-edges/actions/workflows/ci.yml/badge.svg" alt="CI" /></a>
  <a href="https://houssamslk.dev/touchpad-edges/"><img src="https://img.shields.io/badge/Live_3D_Demo-Try_It_Now-38BDF8?style=flat&logo=three.js&logoColor=white" alt="Live 3D Demo" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-white.svg" alt="License: MIT" /></a>
  <a href="#memory-safety--live-benchmarks-2h-42m-soak"><img src="https://img.shields.io/badge/RSS-~848_KB-0EA5E9" alt="Memory" /></a>
</p>

A zero-fork, sub-millisecond native C daemon for Linux (Wayland / Hyprland / Omarchy) that turns the edges and top corners of an I2C Precision Touchpad into smooth, dynamic **0–100% Volume & Brightness sliders** and instant **Media Play/Pause & Mute** hot corners — without moving the cursor, triggering accidental clicks, or breaking multi-finger gestures.

**[Try the Interactive 3D Demo →](https://houssamslk.dev/touchpad-edges/)**

<p align="center">
  <a href="https://houssamslk.dev/touchpad-edges/">
    <img src="demo/public/images/hero-trackpad.png" alt="Touchpad Edges — Matte dark titanium laptop trackpad with optical cyan edge rails" width="100%" />
  </a>
</p>

---

## Surface Map & Controls

Designed around the `ELAN0524:00 04F3:3215` Precision Touchpad (`123.0 × 74.7 mm`, `3864 × 2347` grid, ~798 DPI, 5-finger multitouch):

```text
+---------------+-----------------------------------+---------------+
|  TOP-LEFT     |            TOP EDGE               |  TOP-RIGHT    |
|  Tap: Play/   |         (~13.4 mm)                |  Tap: Mute    |
|       Pause   |      Slide: Media Seek            |       Toggle  |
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
| **Top edge slide** | Top ~13.4 mm strip (between corners) | Horizontal **Media Seek** (`MPRIS2`) — slide right to seek forward, left to scrub backward (auto-bypasses to normal touchpad when no seekable player is open) |
| **Top-Left quick tap** | Top-left ~21.5 × 20.2 mm | Instant **Media Play / Pause** |
| **Top-Right quick tap** | Top-right ~21.5 × 20.2 mm | Instant **Audio Mute Toggle** |

### Built-In Escape Hatches
- **Move inward horizontally** (or **downward** from the top edge) → seamlessly switches to normal cursor movement.
- **Place a 2nd finger** or **click physically** → immediately flushes buffered events to normal passthrough so multi-finger gestures and clicks never feel blocked.
- **Start in the center** and drag across an edge → stays in normal passthrough until all fingers lift.
- **Daemon stopped or crashed** → Linux kernel immediately releases `EVIOCGRAB` and restores direct physical touchpad input.

---

## Architecture & Performance

Instead of shelling out to `wpctl`, `brightnessctl`, `playerctl`, or `omarchy-osd` on every touch frame, `touchpad-edges` spawns **zero subprocesses** and talks directly over persistent in-process sockets:

| Subsystem | Implementation | Typical Latency |
|---|---|---|
| **Input Intercept & Clone** | `evdev` (`EVIOCGRAB`) + 1:1 `/dev/uinput` (`BUS_VIRTUAL`) passthrough with MT Type B state resync | ~5 µs |
| **Volume & Mute** | Persistent `libpulse` (`pa_threaded_mainloop`) connection to PipeWire-Pulse | ~0.2 ms |
| **Display Brightness** | Persistent `sd-bus` (`NO_REPLY_EXPECTED`) calls to `org.freedesktop.login1.Session.SetBrightness` | ~0.4 ms |
| **Media Seek** | Persistent session `sd-bus` (`NameOwnerChanged` passive tracking + `NO_REPLY_EXPECTED` `Seek`) | ~0.3 ms |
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
├── manifest.json                    # Omarchy shell plugin manifest (io.github.shoussam.touchpad-edges)
├── BarWidget.qml                    # Native Omarchy bar widget & live popup control center
├── touchpad-edges-ctl               # Safe allowlisted config/service control helper
├── preview.png                      # Marketplace preview image
├── i18n/                            # Translations (en.json)
├── install.sh                       # One-command installer (daemon + udev + systemd + Omarchy plugin)
├── config/
│   └── config.conf                  # Well-documented default runtime config (installed to ~/.config/)
├── config.h                         # Compile-time fallback defaults
├── Makefile                         # Build, static analysis, ASan/UBSan tests, install
├── src/
│   ├── main.c                       # CLI (--config, --print-config, --debug, --test), SIGHUP reload, poll()
│   ├── runtime_config.c / .h        # Zero-malloc key=value config parser & validator
│   ├── gesture.c / gesture.h        # Pure zero-I/O MT Type B edge-slider & hot-corner engine
│   ├── evdev_uinput.c / .h          # Physical touchpad discovery & 1:1 uinput clone
│   ├── audio.c / audio.h            # Persistent libpulse volume & mute controller
│   ├── brightness.c / .h            # Persistent sd-bus NO_REPLY_EXPECTED backlight controller
│   ├── media.c / media.h            # Non-blocking async sd-bus MPRIS2 media seek controller
│   └── osd.c / osd.h                # Direct AF_UNIX Omarchy shell IPC
├── tests/
│   ├── test_gesture.c               # 17 unit/config/regression tests + 40,000-frame fuzz stress test
│   └── test_media.c                 # Media/brightness disabled-guard & OSD overflow/format tests
├── systemd/
│   └── touchpad-edges.service       # User systemd service (ExecReload=SIGHUP, MemoryMax=48M)
└── udev/
    └── 70-touchpad-edges.rules      # Targeted uaccess ACL (touchpad only, never keyboards)
```

---

## Requirements

- Linux with `uinput` kernel module and `systemd-logind`
- PipeWire (`pipewire-pulse`) + `libpulse` headers
- `libsystemd` (`sd-bus`) headers
- `gcc`, `make`, `pkg-config`
- *(Optional)* Omarchy shell (`omarchy-shell-*.sock`) for on-screen OSD bars and media Play/Pause IPC

---

## Quick Install (Daemon + Universal udev + Omarchy Plugin)

Works out of the box on **any Linux laptop** with a multitouch touchpad and `/sys/class/backlight/` (`auto` hardware detection). Because Git tags are mutable, always check out an **immutable 40-character reviewed commit SHA** (never a bare branch or tag) and pass it to `./install.sh --expect-commit`:

```bash
REVIEWED_SHA="32a12773e2ecf5494e845a4ebcba8ec411f8797d"
git clone --no-checkout https://github.com/SHoussam/touchpad-edges.git
cd touchpad-edges
git checkout --detach "$REVIEWED_SHA"
./install.sh --expect-commit "$REVIEWED_SHA"
```

> `install.sh` **fails closed** by default: it refuses to build or run `sudo` unless executed from a clean Git checkout matching the exact 40-character `--expect-commit` SHA **and** `udev/70-touchpad-edges.rules` matches its pinned SHA-256 (`045f8262202f91b6880c69dae59030ecef367cfcbede142ef819dc62f9a7bbed`). Non-Git archives and arbitrary local tags are rejected; pass `--allow-unpinned` only for local development builds, and `--daemon-only` if the Omarchy plugin is already managed by the marketplace.

### Install with an AI Agent

Using **Antigravity**, **Claude Code**, **Codex**, **OpenCode**, or **Cursor**? Copy the ready-to-use prompt in **[INSTALL_PROMPT.md](INSTALL_PROMPT.md)** and paste it to your agent — it will check dependencies, run static analysis & tests, install the daemon + targeted udev rule, verify live status, and set up the Omarchy bar plugin automatically.

Or build and verify manually:

```bash
make analyze   # GCC -fanalyzer + -Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion
make test      # 17 gesture/config tests + 5 media/brightness guard tests + 40,000-frame ASan/UBSan stress
make install   # Installs binary, systemd unit, and default ~/.config/touchpad-edges/config.conf (if missing)
```

### Manual udev Permission Setup

The universal rule is numbered **`70-`** (before systemd's `73-seat-late.rules`) so `uaccess` applies automatically to any physical touchpad without adding your user to the `input` group (keeping keyboards protected). It also tags the `BUS_VIRTUAL` clone as `ID_INPUT_TOUCHPAD_INTEGRATION="internal"` so `libinput` preserves `disable_while_typing`:

```bash
echo "045f8262202f91b6880c69dae59030ecef367cfcbede142ef819dc62f9a7bbed  udev/70-touchpad-edges.rules" | sha256sum -c -
sudo install -Dm644 udev/70-touchpad-edges.rules /etc/udev/rules.d/70-touchpad-edges.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=input
systemctl --user enable touchpad-edges.service
systemctl --user restart touchpad-edges.service
```

### Omarchy Shell Plugin (`io.github.shoussam.touchpad-edges`)

Install directly via Omarchy's plugin CLI (or via `./install.sh`):

```bash
omarchy plugin add https://github.com/SHoussam/touchpad-edges.git --enable
```

- **Left-click**: Opens the live popup card with a mini zone diagram, master on/off switch, per-zone & OSD toggles (instant `SIGHUP` hot-reload), and Compact / Balanced / Wide edge-strip presets.
- **Right-click**: Quickly pauses or resumes `touchpad-edges.service`.
- **Add to your bar**:
  ```bash
  omarchy bar put io.github.shoussam.touchpad-edges --section right
  ```

---

## Removal

To cleanly remove both the Omarchy shell plugin and the background daemon:

```bash
# 1. Remove from the Omarchy bar and plugin directory
omarchy bar remove io.github.shoussam.touchpad-edges || true
rm -rf ~/.config/omarchy/plugins/io.github.shoussam.touchpad-edges
omarchy-shell -q shell reloadPlugins || true

# 2. Stop and remove the daemon, systemd service, udev rule, and optional config
systemctl --user disable --now touchpad-edges.service || true
rm -f ~/.local/bin/touchpad-edges ~/.config/systemd/user/touchpad-edges.service
systemctl --user daemon-reload
sudo rm -f /etc/udev/rules.d/70-touchpad-edges.rules
sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=input
# Optional: remove your personal config file
rm -rf ~/.config/touchpad-edges
```

> **Note for Hyprland device-scoped bindings**: When `touchpad-edges` creates its virtual clone, Hyprland may register it with a `-1` suffix (e.g., `elan0524:00-04f3:3215-touchpad-1`). Include both names in any device-scoped Hyprland binds.

---

## Configuration & Disabling Modules

`touchpad-edges` reads a plain `key = value` runtime config file at **`~/.config/touchpad-edges/config.conf`** (or `$XDG_CONFIG_HOME/touchpad-edges/config.conf`, or `--config <path>`). If the file is missing, it falls back cleanly to built-in defaults in [config.h](config.h). See the fully documented template in [config/config.conf](config/config.conf).

### Disabling Individual Parts
Every zone and backend can be toggled independently — turning a zone off returns that area immediately to normal touchpad input with zero latency:

```ini
[modules]
enable_right_edge = true    # Disable right edge slider
enable_left_edge  = true    # Disable left edge slider
enable_top_left   = true    # Disable top-left corner tap
enable_top_right  = true    # Disable top-right corner tap
enable_osd        = true    # Disable Omarchy OSD popups (silent mode)
enable_audio      = true    # Disable PipeWire/libpulse backend (restart to toggle)
enable_brightness = true    # Disable systemd-logind D-Bus backend (restart to toggle)
```

### Remapping Actions & Tuning Feel

| Key | Default | Allowed Values / Range |
|---|---|---|
| `right_edge_action` / `left_edge_action` | `volume` / `brightness` | `volume`, `brightness`, `none` |
| `top_left_action` / `top_right_action` | `play_pause` / `mute` | `play_pause`, `mute`, `none` |
| `brightness_min_percent` | `1` | `1..50` (floor at bottom of rail) |
| `volume_max_percent` | `100` | `10..150` (ceiling at top of rail) |
| `unmute_on_volume_slide` | `true` | `true` / `false` |
| `side_edge_width` | `0.140` (~17.2 mm) | `0.02..0.35` |
| `corner_width` / `corner_height` | `0.175` / `0.270` | `0.05..0.35` / `0.05..0.45` |
| `rail_margin` | `0.080` (~6.0 mm) | `0.00..0.25` |
| `slide_start_threshold` | `65` (~2.1 mm) | `10..400` sensor units |
| `smoothing_alpha` | `0.48` | `0.05..1.00` (lower = smoother) |
| `device_vendor` / `device_product` | `0x04f3` / `0x3215` | Startup-only (restart service) |
| `backlight_device` | `intel_backlight` | Startup-only (`/sys/class/backlight/*`) |

### Live Hot-Reload (No Recompile, No Restart)

After editing `~/.config/touchpad-edges/config.conf`, apply changes live without dropping your touchpad grab:

```bash
# Verify your parsed config first
touchpad-edges --print-config

# Live reload [modules], [actions], [geometry], and [feel] via SIGHUP
systemctl --user reload touchpad-edges.service

# Full restart (only needed if you changed [hardware] or enable_audio / enable_brightness)
systemctl --user restart touchpad-edges.service
```

---

## Interactive 3D Web Demo

Try the interactive 3D trackpad right in your browser at **[houssamslk.dev/touchpad-edges](https://houssamslk.dev/touchpad-edges/)**, or run it locally from `demo/`:

```bash
cd demo
npm install
npm run dev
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

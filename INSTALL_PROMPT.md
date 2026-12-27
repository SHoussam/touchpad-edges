# AI Agent Install Prompt for Touchpad Edges

Copy the prompt below and paste it into any coding agent (**Antigravity**, **Claude Code**, **Codex**, **OpenCode**, **Cursor**, etc.) to automatically install, configure, and verify **Touchpad Edges** on your Linux laptop.

---

```text
Install and set up Touchpad Edges (https://github.com/SHoussam/touchpad-edges) on my Linux machine so I can slide the right edge of my trackpad for Volume (0-100%), slide the left edge for Brightness (1-100%), tap the top-left corner for Media Play/Pause, and tap the top-right corner for Mute.

Follow these steps carefully and verify each step before moving on:

1. Pre-flight environment check:
   - Verify this machine is running Linux with a physical multitouch touchpad (`grep -iE 'Name=.*(touchpad|trackpad|elan|synaptics|syna|apple)' /proc/bus/input/devices`), a backlight under `/sys/class/backlight/`, PipeWire/PulseAudio (`pactl info` or `wpctl status`), and `systemd --user`.
   - Check that build tools and headers are installed: `gcc`, `make`, `pkg-config`, `git`, `libpulse`, and `libsystemd` (`pkg-config --cflags --libs libpulse libsystemd`).
   - If any build dependency is missing, tell me the exact package install command for my distro (Arch/Omarchy: `sudo pacman -S --needed base-devel pkgconf libpulse systemd-libs`; Ubuntu/Debian: `sudo apt install -y gcc make pkg-config libpulse-dev libsystemd-dev`; Fedora: `sudo dnf install -y gcc make pkgconf-pkg-config pulseaudio-libs-devel systemd-devel`) and install only after I confirm.

2. Clone a pinned release tag and verify the repository:
   - Clone a reviewed release tag (`git clone --branch v1.1.1 --depth 1 https://github.com/SHoussam/touchpad-edges.git ~/.local/src/touchpad-edges`) instead of an unpinned default branch.
   - Run `make analyze && make test` to verify zero compiler/analyzer warnings and passing unit + ASan/UBSan tests on my machine.

3. Build and install:
   - Run `make install` to install `~/.local/bin/touchpad-edges`, `~/.config/systemd/user/touchpad-edges.service`, and the default `~/.config/touchpad-edges/config.conf` (which uses `auto` hardware detection for any touchpad and backlight).
   - Install the targeted universal udev rule (`udev/70-touchpad-edges.rules`) into `/etc/udev/rules.d/70-touchpad-edges.rules` (numbered 70 so systemd's `73-seat-late.rules` applies `uaccess` ONLY to physical touchpads, never keyboards, without adding me to the `input` group), then reload and trigger udev:
     ```bash
     sudo install -Dm644 udev/70-touchpad-edges.rules /etc/udev/rules.d/70-touchpad-edges.rules
     sudo udevadm control --reload-rules
     sudo udevadm trigger --subsystem-match=input
     ```
   - Enable and start the user service: `systemctl --user enable --now touchpad-edges.service`.

4. Verify it is live and healthy:
   - Check `systemctl --user status touchpad-edges.service --no-pager` and `journalctl --user -u touchpad-edges.service -n 10 --no-pager`.
   - Confirm the daemon reports `active on /dev/input/event*` with no permission errors, and confirm normal cursor movement is preserved.
   - If `/dev/input/event*` permission fails, verify `getfacl` on the touchpad event node shows my user has `rw-` via `uaccess`.

5. Optional desktop integrations (detect automatically):
   - If I am running **Omarchy** (`~/.config/omarchy` exists or `command -v omarchy` succeeds):
     - Install the native Omarchy shell plugin (`manifest.json`, `BarWidget.qml`, `touchpad-edges-ctl`, `preview.png`, `i18n/`) into `~/.config/omarchy/plugins/io.github.shoussam.touchpad-edges/`, make `touchpad-edges-ctl` executable, run `omarchy plugin validate ~/.config/omarchy/plugins/io.github.shoussam.touchpad-edges`, reload plugins (`omarchy-shell -q shell reloadPlugins`), and ask if I want it added to the bar (`omarchy bar put io.github.shoussam.touchpad-edges --section right`).
   - If I am running **Hyprland**:
     - Check if my Hyprland config has any device-scoped touchpad bindings; if so, note that the virtual passthrough touchpad may register with a `-1` suffix (check `hyprctl devices`) and offer to include it so existing touchpad bindings keep working.

6. Finish with a concise summary:
   - Report the detected touchpad device, backlight device, service status, RAM usage, and remind me that I can customize or disable any zone anytime in `~/.config/touchpad-edges/config.conf` and hot-reload live with `systemctl --user reload touchpad-edges.service` (or pause anytime with `systemctl --user stop touchpad-edges.service`).
```

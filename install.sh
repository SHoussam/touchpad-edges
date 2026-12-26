#!/bin/bash
# One-command installer for touchpad-edges (native C daemon + udev rule + Omarchy shell plugin).
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PLUGIN_ID="io.github.shoussam.touchpad-edges"
PLUGIN_DST="${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/plugins/$PLUGIN_ID"

echo "==> Building and installing touchpad-edges daemon..."
make -C "$REPO_DIR" clean
make -C "$REPO_DIR" install
make -C "$REPO_DIR" clean

echo "==> Installing universal touchpad udev rule (requires sudo)..."
sudo install -Dm644 "$REPO_DIR/udev/70-touchpad-edges.rules" /etc/udev/rules.d/70-touchpad-edges.rules
sudo rm -f /etc/udev/rules.d/70-elan-touchpad-edges.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=input

echo "==> Enabling and starting touchpad-edges.service..."
systemctl --user enable --now touchpad-edges.service

if [[ -d "${XDG_CONFIG_HOME:-$HOME/.config}/omarchy" ]] || command -v omarchy >/dev/null 2>&1; then
  echo "==> Installing Omarchy shell plugin ($PLUGIN_ID)..."
  mkdir -p "$PLUGIN_DST"
  rm -rf "$PLUGIN_DST"
  mkdir -p "$PLUGIN_DST"
  cp -r "$REPO_DIR/manifest.json" "$REPO_DIR/BarWidget.qml" "$REPO_DIR/touchpad-edges-ctl" \
        "$REPO_DIR/preview.png" "$REPO_DIR/i18n" "$PLUGIN_DST/"
  chmod +x "$PLUGIN_DST/touchpad-edges-ctl"
  if command -v omarchy-shell >/dev/null 2>&1; then
    omarchy-shell -q shell reloadPlugins || true
  fi
  echo "==> Add to your Omarchy bar anytime with:"
  echo "    omarchy bar put $PLUGIN_ID --section right"
fi

echo "==> Done! Touchpad Edges is active."

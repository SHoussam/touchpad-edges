#!/bin/bash
# Installer for touchpad-edges (native C daemon + udev rule + Omarchy shell plugin).
# Requires a pinned release tag checkout by default; pass --allow-unpinned for local dev builds.
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PLUGIN_ID="io.github.shoussam.touchpad-edges"
PLUGIN_DST="${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/plugins/$PLUGIN_ID"
ALLOW_UNPINNED=0

for arg in "$@"; do
  case "$arg" in
    --allow-unpinned) ALLOW_UNPINNED=1 ;;
    -h|--help)
      echo "Usage: ./install.sh [--allow-unpinned]"
      echo "Installs touchpad-edges from a tagged release checkout (pass --allow-unpinned for dev branches)."
      exit 0
      ;;
    *)
      echo "Unknown option: $arg" >&2
      exit 1
      ;;
  esac
done

if command -v git >/dev/null 2>&1 && git -C "$REPO_DIR" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  COMMIT_SHA="$(git -C "$REPO_DIR" rev-parse HEAD)"
  TAG_NAME="$(git -C "$REPO_DIR" describe --tags --exact-match 2>/dev/null || true)"
  if [[ -n "$TAG_NAME" ]]; then
    echo "==> Installing pinned release $TAG_NAME ($COMMIT_SHA)"
  elif (( ALLOW_UNPINNED )); then
    echo "==> Installing unpinned revision $COMMIT_SHA (--allow-unpinned)"
  else
    echo "Refusing to install an unpinned checkout ($COMMIT_SHA)." >&2
    echo "Check out a reviewed release tag first, e.g.:" >&2
    echo "  git clone --branch v1.1.1 --depth 1 https://github.com/SHoussam/touchpad-edges.git" >&2
    echo "Or re-run with: ./install.sh --allow-unpinned" >&2
    exit 1
  fi
fi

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
systemctl --user enable touchpad-edges.service
systemctl --user restart touchpad-edges.service

if [[ -d "${XDG_CONFIG_HOME:-$HOME/.config}/omarchy" ]] || command -v omarchy >/dev/null 2>&1; then
  echo "==> Installing Omarchy shell plugin ($PLUGIN_ID)..."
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

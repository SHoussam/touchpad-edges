#!/bin/bash
# Installer for touchpad-edges (native C daemon + udev rule + Omarchy shell plugin).
# Fail-closed by default: requires a clean Git checkout matching --expect-commit <40-hex-sha>
# and verifies udev/70-touchpad-edges.rules SHA-256 before invoking sudo.
# Pass --allow-unpinned only for local development builds.
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PLUGIN_ID="io.github.shoussam.touchpad-edges"
PLUGIN_DST="${XDG_CONFIG_HOME:-$HOME/.config}/omarchy/plugins/$PLUGIN_ID"
UDEV_RULE_PATH="$REPO_DIR/udev/70-touchpad-edges.rules"
EXPECTED_UDEV_SHA256="045f8262202f91b6880c69dae59030ecef367cfcbede142ef819dc62f9a7bbed"

EXPECT_COMMIT=""
ALLOW_UNPINNED=0
DAEMON_ONLY=0

while (($#)); do
  case "$1" in
    --expect-commit)
      if (($# < 2)); then
        echo "Missing 40-character commit SHA after --expect-commit" >&2
        exit 1
      fi
      EXPECT_COMMIT="$2"
      shift 2
      ;;
    --expect-commit=*)
      EXPECT_COMMIT="${1#--expect-commit=}"
      shift
      ;;
    --daemon-only)
      DAEMON_ONLY=1
      shift
      ;;
    --allow-unpinned)
      ALLOW_UNPINNED=1
      shift
      ;;
    -h|--help)
      cat <<'EOF'
Usage: ./install.sh --expect-commit <40-char-sha> [--daemon-only]
       ./install.sh --allow-unpinned [--daemon-only]

Options:
  --expect-commit <sha>  Require a clean Git checkout at this exact 40-char commit SHA
                         and verify udev/70-touchpad-edges.rules SHA-256 before sudo.
  --daemon-only          Install daemon, systemd unit, and udev rule without overwriting
                         an existing Omarchy marketplace plugin installation.
  --allow-unpinned       Bypass commit/clean-tree checks for local development builds.
EOF
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      exit 1
      ;;
  esac
done

verify_udev_sha256() {
  if [[ ! -f "$UDEV_RULE_PATH" ]]; then
    echo "Refusing install: missing $UDEV_RULE_PATH" >&2
    exit 1
  fi
  if ! command -v sha256sum >/dev/null 2>&1; then
    echo "Refusing install: sha256sum is required to verify privileged udev rules." >&2
    exit 1
  fi
  local actual_sha
  actual_sha="$(sha256sum "$UDEV_RULE_PATH" | awk '{print tolower($1)}')"
  if [[ "$actual_sha" != "$EXPECTED_UDEV_SHA256" ]]; then
    echo "Refusing install: udev/70-touchpad-edges.rules SHA-256 mismatch." >&2
    echo "  expected: $EXPECTED_UDEV_SHA256" >&2
    echo "  actual:   $actual_sha" >&2
    exit 1
  fi
}

if (( ALLOW_UNPINNED )); then
  echo "==> WARNING: installing unpinned local build (--allow-unpinned)" >&2
else
  # Fail closed: require an immutable 40-hex commit SHA (reject mutable tags, branches, and non-Git copies)
  if [[ ! "$EXPECT_COMMIT" =~ ^[0-9a-fA-F]{40}$ ]]; then
    echo "Refusing to install without an immutable 40-character commit SHA." >&2
    echo "Usage: ./install.sh --expect-commit <40-char-commit-sha>" >&2
    echo "Or pass --allow-unpinned for local development builds." >&2
    exit 1
  fi
  EXPECT_COMMIT="${EXPECT_COMMIT,,}"

  if ! command -v git >/dev/null 2>&1; then
    echo "Refusing install: git is required to verify the checked-out commit." >&2
    exit 1
  fi
  TOPLEVEL="$(git -C "$REPO_DIR" rev-parse --show-toplevel 2>/dev/null || true)"
  if [[ -z "$TOPLEVEL" || "$(cd "$TOPLEVEL" && pwd -P)" != "$(cd "$REPO_DIR" && pwd -P)" ]]; then
    echo "Refusing install: $REPO_DIR is not a Git repository checkout (cannot verify commit $EXPECT_COMMIT)." >&2
    echo "Clone the repository and check out the reviewed commit SHA first, or pass --allow-unpinned." >&2
    exit 1
  fi

  COMMIT_SHA="$(git -C "$REPO_DIR" rev-parse --verify HEAD^{commit} 2>/dev/null || true)"
  COMMIT_SHA="${COMMIT_SHA,,}"
  if [[ "$COMMIT_SHA" != "$EXPECT_COMMIT" ]]; then
    echo "Refusing install: checked-out commit does not match --expect-commit." >&2
    echo "  expected: $EXPECT_COMMIT" >&2
    echo "  actual:   ${COMMIT_SHA:-<unknown>}" >&2
    echo "Run: git checkout --detach $EXPECT_COMMIT" >&2
    exit 1
  fi

  if [[ -n "$(git -C "$REPO_DIR" status --porcelain --untracked-files=normal)" ]]; then
    echo "Refusing install: Git working tree has uncommitted or untracked changes." >&2
    echo "Clean the checkout or pass --allow-unpinned for local development builds." >&2
    exit 1
  fi

  verify_udev_sha256
  echo "==> Verified clean Git checkout at immutable commit $COMMIT_SHA"
  echo "==> Verified udev/70-touchpad-edges.rules SHA-256 ($EXPECTED_UDEV_SHA256)"
fi

echo "==> Building and installing touchpad-edges daemon..."
make -C "$REPO_DIR" clean
make -C "$REPO_DIR" install
make -C "$REPO_DIR" clean

echo "==> Installing universal touchpad udev rule (requires sudo)..."
sudo install -Dm644 "$UDEV_RULE_PATH" /etc/udev/rules.d/70-touchpad-edges.rules
sudo rm -f /etc/udev/rules.d/70-elan-touchpad-edges.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=input

echo "==> Enabling and starting touchpad-edges.service..."
systemctl --user enable touchpad-edges.service
systemctl --user restart touchpad-edges.service

if (( ! DAEMON_ONLY )) && { [[ -d "${XDG_CONFIG_HOME:-$HOME/.config}/omarchy" ]] || command -v omarchy >/dev/null 2>&1; }; then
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

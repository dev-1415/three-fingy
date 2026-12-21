#!/usr/bin/env bash
#
# win11swipe installer — Windows 10/11 style 3-finger swipe window switcher
# for KWin (KDE Plasma 6 on Wayland).
#
# What it does:
#   1. Builds the KWin plugin (build/win11swipe.so) with cmake + make.
#   2. Installs the plugin into the system KWin plugin directory
#      (/usr/lib/qt6/plugins/kwin/plugins/) — requires sudo.
#   3. Installs the QML window switcher package into
#      ~/.local/share/kwin/tabbox/win11_grid/.
#   4. Points kwinrc at the new layout ([TabBox] LayoutName=win11_grid),
#      remembering the previous value for the uninstaller.
#   5. Installs the pacman hook + rebuild helper so the plugin is rebuilt
#      automatically after `kwin` package upgrades (skip with --no-hook).
#
# Usage: ./scripts/install.sh [--no-hook]
#
# After installing, restart KWin (log out and back in) for the plugin to
# load, then follow docs/TESTING.md.

set -euo pipefail

SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$SRC_DIR/build"

PLUGIN_ID="win11swipe"
PLUGIN_SO="$PLUGIN_ID.so"
LAYOUT_NAME="win11_grid"

PKG_SRC_DIR="$SRC_DIR/tabbox"
PKG_DEST_DIR="$HOME/.local/share/kwin/tabbox/$LAYOUT_NAME"

STATE_DIR="$HOME/.local/state/$PLUGIN_ID"
PREV_LAYOUT_FILE="$STATE_DIR/prev-layout-name"

INSTALL_HOOK=1
for arg in "$@"; do
    case "$arg" in
        --no-hook) INSTALL_HOOK=0 ;;
        -h|--help)
            sed -n '2,20p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            echo "error: unknown option '$arg' (try --help)" >&2
            exit 1
            ;;
    esac
done

log()  { printf '\033[1;32m==\033[0m %s\n' "$*"; }
die()  { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

# --------------------------------------------------------------------------
# 0. Sanity checks
# --------------------------------------------------------------------------
command -v cmake >/dev/null || die "cmake is not installed (pacman -S cmake)"
command -v make  >/dev/null || die "make is not installed (pacman -S base-devel)"
command -v g++   >/dev/null || die "g++ is not installed (pacman -S base-devel)"
[ -f /usr/include/kwin/plugin.h ] || die "KWin headers not found — install the 'kwin' package"

# Detect the system KWin plugin directory (works for the standard Arch/Qt6
# layout and the /usr/lib/plugins alternative).
SYSTEM_PLUGIN_DIR=""
for d in /usr/lib/qt6/plugins/kwin/plugins /usr/lib/plugins/kwin/plugins; do
    if [ -d "$d" ]; then
        SYSTEM_PLUGIN_DIR="$d"
        break
    fi
done
[ -n "$SYSTEM_PLUGIN_DIR" ] || die "could not detect the KWin plugin directory (expected .../kwin/plugins)"

command -v kwriteconfig6 >/dev/null || die "kwriteconfig6 not found (pacman -S kconfig)"

# --------------------------------------------------------------------------
# 1. Build
# --------------------------------------------------------------------------
log "Building $PLUGIN_ID ..."
cmake -S "$SRC_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD_DIR" -- -j"$(nproc)" >/dev/null
[ -f "$BUILD_DIR/$PLUGIN_SO" ] || die "build produced no $PLUGIN_SO"
log "Build ok: $BUILD_DIR/$PLUGIN_SO"

# --------------------------------------------------------------------------
# 2. Install the plugin (system, needs sudo)
# --------------------------------------------------------------------------
log "Installing plugin to $SYSTEM_PLUGIN_DIR/ (sudo required) ..."
sudo install -Dm755 "$BUILD_DIR/$PLUGIN_SO" "$SYSTEM_PLUGIN_DIR/$PLUGIN_SO"

# --------------------------------------------------------------------------
# 3. Install the QML switcher package (user, no sudo)
# --------------------------------------------------------------------------
log "Installing window switcher package to $PKG_DEST_DIR ..."
mkdir -p "$PKG_DEST_DIR"
cp "$PKG_SRC_DIR/metadata.json" "$PKG_DEST_DIR/metadata.json"
rm -rf "$PKG_DEST_DIR/contents"
cp -r "$PKG_SRC_DIR/contents" "$PKG_DEST_DIR/contents"

# --------------------------------------------------------------------------
# 4. Select the layout in kwinrc (remember the old value)
# --------------------------------------------------------------------------
mkdir -p "$STATE_DIR"
PREV_LAYOUT=""
if command -v kreadconfig6 >/dev/null; then
    PREV_LAYOUT="$(kreadconfig6 --file kwinrc --group TabBox --key LayoutName 2>/dev/null || true)"
fi
# Only remember the previous value when we are actually changing it, so that
# re-running the installer does not overwrite the stored original with
# "win11_grid" itself.
if [ "$PREV_LAYOUT" != "$LAYOUT_NAME" ]; then
    printf '%s' "$PREV_LAYOUT" > "$PREV_LAYOUT_FILE"
fi
kwriteconfig6 --file kwinrc --group TabBox --key LayoutName "$LAYOUT_NAME"
log "kwinrc: [TabBox] LayoutName set to '$LAYOUT_NAME' (previous: '${PREV_LAYOUT:-<unset, default thumbnail_grid>}')"

# --------------------------------------------------------------------------
# 5. pacman hook (rebuild after kwin upgrades)
# --------------------------------------------------------------------------
if [ "$INSTALL_HOOK" = "1" ]; then
    log "Installing pacman rebuild hook ..."
    HOOK_SRC="$SRC_DIR/packaging/win11swipe-rebuild.hook"
    HELPER_SRC="$SRC_DIR/packaging/win11swipe-rebuild.sh"
    [ -f "$HOOK_SRC" ] && [ -f "$HELPER_SRC" ] || die "pacman hook templates missing from packaging/"

    HOOK_TMP="$(mktemp)"
    sed "s|@SRC_DIR@|$SRC_DIR|g; s|@PLUGIN_SO@|$PLUGIN_SO|g; s|@SYSTEM_PLUGIN_DIR@|$SYSTEM_PLUGIN_DIR|g" \
        "$HELPER_SRC" > "$HOOK_TMP"
    sudo install -Dm755 "$HOOK_TMP" /usr/local/bin/win11swipe-rebuild
    rm -f "$HOOK_TMP"

    sudo install -Dm644 "$HOOK_SRC" /etc/pacman.d/hooks/win11swipe-rebuild.hook
    log "Hook installed: /etc/pacman.d/hooks/win11swipe-rebuild.hook -> /usr/local/bin/win11swipe-rebuild"
else
    log "Skipping pacman hook (--no-hook)."
fi

# --------------------------------------------------------------------------
# Done
# --------------------------------------------------------------------------
cat <<EOF

$PLUGIN_ID installed.

Next steps:
  1. Restart KWin so the plugin loads: log out and log back in
     (a nested test session works too — see docs/TESTING.md).
  2. Verify the plugin loaded:
       qdbus org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadedPlugins
     (should list "$PLUGIN_ID")
  3. Test the gesture: open a few windows, then swipe left/right with
     three fingers on the touchpad. Full instructions: docs/TESTING.md

Tuning: ~/.config/$PLUGIN_ID/config.ini is created on first KWin start
(deadzone / wrong_direction_max / step_x / step_y; reloaded live).

Disable without uninstalling:
  kwriteconfig6 --file kwinrc --group Plugins --key ${PLUGIN_ID}Enabled --value false
  (then restart KWin)
EOF

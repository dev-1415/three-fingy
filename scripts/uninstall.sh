#!/usr/bin/env bash
#
# win11swipe uninstaller.
#
# Removes:
#   - the KWin plugin from the system plugin directory (sudo),
#   - the QML window switcher package from ~/.local/share/kwin/tabbox/,
#   - the pacman rebuild hook + helper,
# and restores the previous [TabBox] LayoutName in kwinrc (or removes the
# key so KWin falls back to the default layout).
#
# Your tuning file (~/.config/win11swipe/) is kept; remove it manually if
# you want a fully clean system.
#
# Usage: ./scripts/uninstall.sh

set -euo pipefail

SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

PLUGIN_ID="win11swipe"
PLUGIN_SO="$PLUGIN_ID.so"
LAYOUT_NAME="win11_grid"

PKG_DEST_DIR="$HOME/.local/share/kwin/tabbox/$LAYOUT_NAME"
STATE_DIR="$HOME/.local/state/$PLUGIN_ID"
PREV_LAYOUT_FILE="$STATE_DIR/prev-layout-name"

log() { printf '\033[1;32m==\033[0m %s\n' "$*"; }

# --------------------------------------------------------------------------
# 1. Remove the plugin (system)
# --------------------------------------------------------------------------
for d in /usr/lib/qt6/plugins/kwin/plugins /usr/lib/plugins/kwin/plugins; do
    if [ -f "$d/$PLUGIN_SO" ]; then
        log "Removing $d/$PLUGIN_SO (sudo required) ..."
        sudo rm -f "$d/$PLUGIN_SO"
    fi
done

# --------------------------------------------------------------------------
# 2. Remove the QML package (user)
# --------------------------------------------------------------------------
if [ -d "$PKG_DEST_DIR" ]; then
    log "Removing window switcher package $PKG_DEST_DIR ..."
    rm -rf "$PKG_DEST_DIR"
fi

# --------------------------------------------------------------------------
# 3. Restore the previous TabBox layout in kwinrc
# --------------------------------------------------------------------------
if command -v kwriteconfig6 >/dev/null; then
    if [ -f "$PREV_LAYOUT_FILE" ]; then
        PREV_LAYOUT="$(cat "$PREV_LAYOUT_FILE")"
        if [ -n "$PREV_LAYOUT" ]; then
            log "Restoring kwinrc [TabBox] LayoutName to '$PREV_LAYOUT' ..."
            kwriteconfig6 --file kwinrc --group TabBox --key LayoutName "$PREV_LAYOUT"
        else
            log "Removing kwinrc [TabBox] LayoutName (default layout will be used) ..."
            kwriteconfig6 --file kwinrc --group TabBox --key LayoutName --delete
        fi
        rm -f "$PREV_LAYOUT_FILE"
    fi
fi

# --------------------------------------------------------------------------
# 4. Remove the pacman hook + helper
# --------------------------------------------------------------------------
if [ -f /etc/pacman.d/hooks/win11swipe-rebuild.hook ]; then
    log "Removing pacman hook (sudo required) ..."
    sudo rm -f /etc/pacman.d/hooks/win11swipe-rebuild.hook
fi
if [ -f /usr/local/bin/win11swipe-rebuild ]; then
    log "Removing /usr/local/bin/win11swipe-rebuild (sudo required) ..."
    sudo rm -f /usr/local/bin/win11swipe-rebuild
fi

cat <<EOF

$PLUGIN_ID uninstalled.

Notes:
  - Restart KWin (log out / log back in) for the changes to take effect.
  - Your tuning file was kept: ~/.config/$PLUGIN_ID/
    Remove it manually with: rm -rf ~/.config/$PLUGIN_ID
EOF

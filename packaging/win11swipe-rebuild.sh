#!/usr/bin/env bash
#
# win11swipe rebuild helper — invoked as root by the pacman hook after a
# `kwin` package upgrade (see win11swipe-rebuild.hook). Placeholders are
# substituted by scripts/install.sh when the helper is installed to
# /usr/local/bin/win11swipe-rebuild.
#
# Builds in /var/tmp (root-owned) so the user's source tree is never
# polluted with root-owned build artifacts.

set -euo pipefail

SRC_DIR="@SRC_DIR@"
PLUGIN_SO="@PLUGIN_SO@"
SYSTEM_PLUGIN_DIR="@SYSTEM_PLUGIN_DIR@"
BUILD_DIR="/var/tmp/win11swipe-rebuild"
LOG_PREFIX="[win11swipe-rebuild]"

log() { printf '%s %s\n' "$LOG_PREFIX" "$*"; }

# If the source tree is gone (repo moved/deleted), there is nothing to do.
# Don't fail the pacman transaction over it.
if [ ! -f "$SRC_DIR/CMakeLists.txt" ]; then
    log "warning: source tree $SRC_DIR not found — skipping rebuild."
    log "warning: the win11swipe plugin will stay inactive until it is rebuilt."
    exit 0
fi

# Only rebuild if the plugin is (or was) installed system-wide.
if [ ! -f "$SYSTEM_PLUGIN_DIR/$PLUGIN_SO" ] && [ ! -d "$SYSTEM_PLUGIN_DIR" ]; then
    log "warning: $SYSTEM_PLUGIN_DIR not found — skipping rebuild."
    exit 0
fi

log "rebuilding $PLUGIN_SO against the new KWin ..."

if ! cmake -S "$SRC_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release; then
    log "error: cmake configure failed — the plugin was NOT updated."
    log "error: KWin will ignore the stale plugin (IID mismatch) until this is fixed."
    exit 1
fi

if ! cmake --build "$BUILD_DIR" -- -j"$(nproc)"; then
    log "error: build failed — the plugin was NOT updated."
    log "error: KWin will ignore the stale plugin (IID mismatch) until this is fixed."
    exit 1
fi

install -Dm755 "$BUILD_DIR/$PLUGIN_SO" "$SYSTEM_PLUGIN_DIR/$PLUGIN_SO"

log "ok: $SYSTEM_PLUGIN_DIR/$PLUGIN_SO rebuilt. Log out / log back in to activate it."

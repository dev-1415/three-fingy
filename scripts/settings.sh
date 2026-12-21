#!/usr/bin/env bash
#
# Win11 Swipe settings — GUI tuning dialog (zenity form), no terminal needed.
# Writes ~/.config/win11swipe/config.ini; the plugin live-reloads it, so
# gesture changes apply immediately and card transparency applies the next
# time the switcher opens.
#
# Usage:
#   settings.sh          open the dialog
#   settings.sh --print  print current values (for debugging)

set -euo pipefail

CFG="$HOME/.config/win11swipe/config.ini"

if [ ! -f "$CFG" ]; then
    zenity --error --title "Three fingy gesture Windows 10/11" \
        --text "Config file not found:\n$CFG\n\nStart a session with win11swipe once to create it." 2>/dev/null || exit 1
    exit 1
fi

get() { sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "$CFG" | tail -1; }

set_key() {
    local key="$1" val="$2"
    if grep -qE "^[[:space:]]*${key}[[:space:]]*=" "$CFG"; then
        sed -i "s/^[[:space:]]*${key}[[:space:]]*=.*/${key}=${val}/" "$CFG"
    else
        printf '%s=%s\n' "$key" "$val" >> "$CFG"
    fi
}

if [ "${1:-}" = "--print" ]; then
    for k in sensitivity step_x step_y deadzone wrong_direction_max card_style transparent_card; do
        echo "$k=$(get "$k")"
    done
    exit 0
fi

SENS=$(get sensitivity); [ -n "$SENS" ] || SENS=1.0
SX=$(get step_x); [ -n "$SX" ] || SX=90
SY=$(get step_y); [ -n "$SY" ] || SY=90
DZ=$(get deadzone); [ -n "$DZ" ] || DZ=30
WDM=$(get wrong_direction_max); [ -n "$WDM" ] || WDM=70
CS=$(get card_style)
if [ -z "$CS" ]; then
    TC=$(get transparent_card); [ -n "$TC" ] || TC=true
    CS="transparent"
    [ "$TC" = "false" ] && CS="blur"
fi

command -v zenity >/dev/null || { echo "zenity is required (pacman -S zenity)" >&2; exit 1; }

TITLE="Three fingy gesture Windows 10/11"

RESULT=$(zenity --forms --title "$TITLE" \
    --text "All settings in one window. Gesture values apply immediately;\ncard style applies at next login (session QML cache)." \
    --add-entry "Drag sensitivity (0.1-8):" \
    --add-entry "Horizontal step (px):" \
    --add-entry "Vertical step (px):" \
    --add-entry "Deadzone (px):" \
    --add-entry "Wrong-direction max (px):" \
    --add-combo "Card style:" --combo-values "blur|transparent" \
    "$SENS" "$SX" "$SY" "$DZ" "$WDM" "$CS" 2>/dev/null) || exit 0

IFS='|' read -r R_SENS R_SX R_SY R_DZ R_WDM R_CS <<< "$RESULT"

[ -n "$R_SENS" ] && set_key sensitivity "$R_SENS"
[ -n "$R_SX" ] && set_key step_x "$R_SX"
[ -n "$R_SY" ] && set_key step_y "$R_SY"
[ -n "$R_DZ" ] && set_key deadzone "$R_DZ"
[ -n "$R_WDM" ] && set_key wrong_direction_max "$R_WDM"
[ -n "$R_CS" ] && set_key card_style "$R_CS"

zenity --info --title "$TITLE" \
    --text "Saved:\n  sensitivity=$R_SENS\n  step_x=$R_SX px\n  step_y=$R_SY px\n  deadzone=$R_DZ px\n  wrong_direction_max=$R_WDM px\n  card_style=$R_CS\n\nGesture changes are live; card style applies at next login." \
    --timeout 6 2>/dev/null || true

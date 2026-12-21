/*
    win11swipe — gesture tuning configuration.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QString>

namespace Win11Swipe
{

/**
 * Tunable parameters of the 3-finger swipe gesture engine.
 *
 * All distances are expressed in touchpad gesture delta units, i.e. the same
 * scale KWin itself uses for its built-in virtual-desktop swipe threshold
 * (SwipeGesture::s_minimumDelta == 200 units for a full desktop switch).
 */
struct GestureConfig
{
    /// Horizontal travel required before a 3-finger swipe counts as
    /// "horizontal intent" and opens the window switcher.
    double deadzone = 30.0;

    /// Vertical travel that rejects horizontal intent. Once |dy| reaches this
    /// value while still dominating |dx|, the gesture is handed back to KWin
    /// so the native 3-finger up/down gestures keep working.
    double wrongDirectionMax = 70.0;

    /// Horizontal finger travel that moves the grid selection by one tile.
    double stepX = 90.0;

    /// Vertical finger travel that moves the grid selection by one tile.
    double stepY = 90.0;

    /// Drag-gesture sensitivity multiplier: scales incoming touchpad
    /// deltas before they are accumulated (higher = the selection reacts
    /// to smaller finger travel). Clamped to [0.1, 8].
    double sensitivity = 1.0;

    /// Transparent switcher card (false = fully opaque card).
    /// Legacy key; superseded by cardStyle when present.
    bool transparentCard = true;

    /// Card visual style: "transparent" (see-through card) or "blur"
    /// (frosted/acrylic emulation: higher alpha + grain, since a true
    /// backdrop blur is not available for compositor-internal windows).
    QString cardStyle;

    /// Explicit card alpha (0.1-1.0) set from the settings GUI; overrides
    /// the style-derived alpha when valid. < 0 = unset.
    double cardAlpha = -1;
};

/// Path of the user config file (~/.config/win11swipe/config.ini).
QString gestureConfigPath();

/// Load the gesture configuration. Creates the file with documented defaults
/// when it does not exist yet. Values are sanitized into sane ranges so a
/// broken config file can never wedge the gesture engine.
GestureConfig loadGestureConfig();

} // namespace Win11Swipe

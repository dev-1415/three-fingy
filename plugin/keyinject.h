/*
    win11swipe — synthetic key injection helpers.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <kwin/input.h>

#include <cstdint>

namespace Win11Swipe
{

// evdev scan codes from <linux/input-event-codes.h> — stable kernel ABI.
constexpr std::uint32_t KeyEsc = 1;
constexpr std::uint32_t KeyTab = 15;
constexpr std::uint32_t KeyLeftCtrl = 29;
constexpr std::uint32_t KeyLeftShift = 42;
constexpr std::uint32_t KeyLeftAlt = 56;
constexpr std::uint32_t KeyUp = 103;
constexpr std::uint32_t KeyLeft = 105;
constexpr std::uint32_t KeyRight = 106;
constexpr std::uint32_t KeyDown = 108;
constexpr std::uint32_t KeyLeftMeta = 125;
constexpr std::uint32_t KeyW = 17;
constexpr std::uint32_t KeyD = 32;

/**
 * Inject a synthetic key event through KWin's normal input pipeline
 * (KeyboardInputRedirection::processKey). This is the exact code path a
 * physical key press takes, so KWin's XKB modifier state, global-shortcut
 * matching and TabBox grab logic all behave as if the user typed the key:
 *
 *  - pressing the activation modifier updates the XKB modifier state that
 *    TabBox::areModKeysDepressed() checks when opening the switcher;
 *  - pressing Tab then matches the "Walk Through Windows" global shortcut,
 *    which opens the TabBox and grabs keyboard input;
 *  - arrow presses while grabbed are routed to the switcher QML;
 *  - releasing the modifier triggers TabBox::modifiersReleased(), which
 *    accepts (commits) the highlighted window — the same mechanism real
 *    Alt+Tab uses.
 */
void injectKey(std::uint32_t scanCode, KWin::KeyboardKeyState state);

/// Inject a modifier+key shortcut combo (press mod, press key, release key,
/// release mod) through the same pipeline as real key presses.
void injectShortcutCombo(std::uint32_t modifier, std::uint32_t key);

/**
 * Decide which modifier scan code to hold while the switcher is open.
 *
 * Reads the user's actual "Walk Through Windows" binding from
 * kglobalshortcutsrc so Meta+Tab-only setups keep working; falls back to
 * Alt (the KDE default, present in the default Alt+Tab/Meta+Tab pair).
 */
std::uint32_t activationModifierScanCode();

} // namespace Win11Swipe

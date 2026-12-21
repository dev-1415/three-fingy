/*
    win11swipe — synthetic key injection helpers.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "keyinject.h"

#include <kwin/keyboard_input.h>

#include <QStandardPaths>
#include <QSettings>

#include <chrono>

namespace Win11Swipe
{

void injectKey(std::uint32_t scanCode, KWin::KeyboardKeyState state)
{
    const auto time = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch());
    KWin::input()->keyboard()->processKey(scanCode, state, time);
}

std::uint32_t activationModifierScanCode()
{
    // kglobalshortcutsrc stores the KWin internal shortcuts in the [kwin]
    // group; "Walk Through Windows" holds e.g. "Alt+Tab\tMeta+Tab,...".
    const QString path = QStandardPaths::locate(
        QStandardPaths::GenericConfigLocation, QStringLiteral("kglobalshortcutsrc"));
    if (!path.isEmpty()) {
        QSettings shortcuts(path, QSettings::IniFormat);
        shortcuts.beginGroup(QStringLiteral("kwin"));
        const QString sequence = shortcuts.value(QStringLiteral("Walk Through Windows")).toString();
        shortcuts.endGroup();
        if (sequence.contains(QStringLiteral("Alt+Tab"))) {
            return KeyLeftAlt;
        }
        if (sequence.contains(QStringLiteral("Meta+Tab"))) {
            return KeyLeftMeta;
        }
    }
    return KeyLeftAlt;
}

void injectShortcutCombo(std::uint32_t modifier, std::uint32_t key)
{
    injectKey(modifier, KWin::KeyboardKeyState::Pressed);
    injectKey(key, KWin::KeyboardKeyState::Pressed);
    injectKey(key, KWin::KeyboardKeyState::Released);
    injectKey(modifier, KWin::KeyboardKeyState::Released);
}

} // namespace Win11Swipe

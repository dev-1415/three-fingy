/*
    win11swipe — gesture tuning configuration.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "gestureconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace Win11Swipe
{

QString gestureConfigPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("win11swipe/config.ini"));
}

static QString defaultConfigText()
{
    return QStringLiteral(
        "[Gesture]\n"
        "# Windows 10/11 style 3-finger swipe tuning for the win11swipe KWin plugin.\n"
        "#\n"
        "# All distances are in touchpad gesture units — the same scale KWin uses\n"
        "# for its built-in virtual-desktop swipe (a full desktop switch takes\n"
        "# 200 units of travel). Changes apply immediately; no restart needed.\n"
        "\n"
        "# Minimum horizontal travel before a 3-finger swipe is treated as\n"
        "# horizontal intent and opens the window switcher.\n"
        "deadzone=30\n"
        "\n"
        "# Vertical travel that cancels horizontal intent. Once |dy| reaches this\n"
        "# value while still exceeding |dx|, the swipe is handed back to KWin so\n"
        "# the native 3-finger up/down gestures keep working.\n"
        "wrong_direction_max=70\n"
        "\n"
        "# Horizontal finger travel that moves the grid selection by one tile.\n"
        "step_x=90\n"
        "\n"
        "# Vertical finger travel that moves the grid selection by one tile.\n"
        "step_y=90\n"
        "\n"
        "# Drag-gesture sensitivity: scales touchpad deltas before they are\n"
        "# accumulated (higher = the selection reacts to smaller finger\n"
        "# travel). Range 0.1 - 8.\n"
        "sensitivity=1.0\n"
        "\n"
        "# Transparent switcher card (false = fully opaque card).\n"
        "transparent_card=true\n"
        "\n"
        "# Note: 3-finger VERTICAL swipes are consumed by win11swipe instead\n"
        "# of being handed to KWin: KWin 6.8.4-2.1 does not export the\n"
        "# recognizer replay API, and passing vertical swipes through to the\n"
        "# native effect path crashes some KWin builds (Overview partial\n"
        "# activation). 4-finger HORIZONTAL swipes (desktop switching) and\n"
        "# all horizontal behavior are unaffected.\n");
}

static double sanitize(double value, double lower, double upper, double fallback)
{
    if (!std::isfinite(value)) {
        return fallback;
    }
    return std::clamp(value, lower, upper);
}

GestureConfig loadGestureConfig()
{
    const QString path = gestureConfigPath();

    // Make sure the config file exists so users can discover and tune it.
    if (!QFile::exists(path)) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            file.write(defaultConfigText().toUtf8());
        }
    }

    GestureConfig config;
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Gesture"));
    config.deadzone = sanitize(settings.value(QStringLiteral("deadzone"), config.deadzone).toDouble(),
                               1.0, 10000.0, config.deadzone);
    config.wrongDirectionMax = sanitize(settings.value(QStringLiteral("wrong_direction_max"), config.wrongDirectionMax).toDouble(),
                                        1.0, 10000.0, config.wrongDirectionMax);
    config.stepX = sanitize(settings.value(QStringLiteral("step_x"), config.stepX).toDouble(),
                            1.0, 10000.0, config.stepX);
    config.stepY = sanitize(settings.value(QStringLiteral("step_y"), config.stepY).toDouble(),
                            1.0, 10000.0, config.stepY);
    config.sensitivity = sanitize(settings.value(QStringLiteral("sensitivity"), config.sensitivity).toDouble(),
                                  0.1, 8.0, config.sensitivity);
    config.transparentCard = settings.value(QStringLiteral("transparent_card"), config.transparentCard).toBool();
    config.cardStyle = settings.value(QStringLiteral("card_style"), QString()).toString();
    if (config.cardStyle.isEmpty()) {
        // Legacy mapping before card_style existed.
        config.cardStyle = config.transparentCard ? QStringLiteral("transparent")
                                                  : QStringLiteral("blur");
    }
    {
        const double a = settings.value(QStringLiteral("card_alpha"), -1.0).toDouble();
        config.cardAlpha = (a >= 0.1 && a <= 1.0) ? a : -1.0;
    }
    settings.endGroup();
    return config;
}

} // namespace Win11Swipe

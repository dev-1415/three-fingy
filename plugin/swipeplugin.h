/*
    win11swipe — KWin plugin entry point.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <kwin/plugin.h>

#include "gestureconfig.h"
#include "swipefilter.h"

#include <QFileSystemWatcher>
#include <QString>

#include <memory>

namespace Win11Swipe
{

/**
 * The KWin plugin object. Owns the gesture configuration, the synthetic-key
 * modifier choice and the input filter that implements the 3-finger swipe
 * behavior.
 */
class SwipePlugin : public KWin::Plugin
{
    Q_OBJECT

public:
    explicit SwipePlugin();
    ~SwipePlugin() override;

private Q_SLOTS:
    void reloadConfig();

    // Regenerates the QML singleton carrying the visual settings.

private:
    GestureConfig m_config;
    std::uint32_t m_modifierScanCode = 0;
    std::unique_ptr<SwipeFilter> m_filter;
    QFileSystemWatcher m_configWatcher;
    QString m_configPath;
};

} // namespace Win11Swipe

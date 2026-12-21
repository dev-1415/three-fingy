/*
    win11swipe — KWin plugin entry point.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "swipeplugin.h"

#include "gestureconfig.h"
#include "keyinject.h"
#include "visuals.h"

#include <kwin/input.h>

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QtQml>

Q_LOGGING_CATEGORY(lcSwipePlugin, "win11swipe.plugin")

namespace Win11Swipe
{

SwipePlugin::SwipePlugin()
{
    m_configPath = gestureConfigPath();
    m_config = loadGestureConfig();
    m_modifierScanCode = activationModifierScanCode();

    m_filter = std::make_unique<SwipeFilter>(m_config, m_modifierScanCode);

    // Live card-visuals channel for the switcher QML: a registered C++
    // singleton type (org.kde.win11swipe 1.0, type "Visuals") backed by
    // the config watcher. File-based QML singletons proved unresolvable
    // or stale in every QML environment here (dashed filenames never
    // register as types; directory/engine caches keep old values), and
    // failed silently. A registered type with notify signals updates the
    // switcher live on every config save.
    qmlRegisterSingletonType<Visuals>(
        "org.kde.win11swipe", 1, 0, "Visuals",
        [](QQmlEngine *, QJSEngine *) -> QObject * { return new Visuals(); });

    // NOTE: the InputEventFilter constructor does NOT install the filter;
    // it must be installed explicitly. Weight TabBox puts us ahead of
    // KWin's GlobalShortcutFilter (built-in desktop swipe gestures) and the
    // effects system, which is what allows suppressing the native 3-finger
    // horizontal virtual-desktop swipe.
    KWin::input()->installInputEventFilter(m_filter.get());

    // Live-reload the tuning file when the user edits it.
    m_configWatcher.addPath(m_configPath);
    connect(&m_configWatcher, &QFileSystemWatcher::fileChanged,
            this, &SwipePlugin::reloadConfig);

    qCInfo(lcSwipePlugin) << "loaded — 3-finger horizontal swipe opens the Windows-style window switcher"
                          << "(config:" << m_configPath << ")";
}

SwipePlugin::~SwipePlugin()
{
    // ~InputEventFilter uninstalls the filter from InputRedirection.
    m_filter.reset();
}

void SwipePlugin::reloadConfig()
{
    m_config = loadGestureConfig();
    if (m_filter) {
        m_filter->setConfig(m_config);
    }
    // Editors that rewrite the file via a rename drop the inode watch;
    // re-add the path so further edits are still picked up.
    if (!m_configWatcher.files().contains(m_configPath)) {
        m_configWatcher.addPath(m_configPath);
    }
    qCInfo(lcSwipePlugin) << "reloaded gesture configuration from" << m_configPath;
}

} // namespace Win11Swipe

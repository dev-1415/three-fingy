/*
    win11swipe — Windows 10/11 style 3-finger swipe window switcher for KWin.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "swipeplugin.h"

#include <kwin/plugin.h>

#include <memory>

class Win11SwipeFactory : public KWin::PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)

public:
    std::unique_ptr<KWin::Plugin> create() const override
    {
        return std::make_unique<Win11Swipe::SwipePlugin>();
    }
};

#include "main.moc"

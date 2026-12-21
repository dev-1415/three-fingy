/*
    win11swipe — live card visuals for the switcher QML.

    A C++ singleton registered as the QML type "Visuals" under the URI
    org.kde.win11swipe. The switcher QML imports it and binds its
    properties; the config-file watcher reloads on change and emits
    notify signals, so card opacity and style apply live — no QML file
    import, no engine/singleton caches, no restarts.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>

namespace Win11Swipe
{

class Visuals : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double cardAlpha READ cardAlpha NOTIFY visualsChanged)
    Q_PROPERTY(QString cardStyle READ cardStyle NOTIFY visualsChanged)
public:
    explicit Visuals(QObject *parent = nullptr);
    ~Visuals() override;

    double cardAlpha() const { return m_alpha; }
    QString cardStyle() const { return m_style; }

    /// Enables KWin's stock blur behind the switcher window. KWin's
    /// BlurEffect reads the dynamic property "kwin_blur" (a RegionF)
    /// from the window's InternalWindow; the property is set on both the
    /// QWindow and the InternalWindow, and slotWindowAdded() is invoked
    /// to make the effect re-read it. Call only on show/resize — never
    /// per frame or per selection change.
    Q_INVOKABLE void setBlurBehind(QObject *window, bool enabled, int cornerRadius);

Q_SIGNALS:
    void visualsChanged();

private Q_SLOTS:
    void onConfigFileChanged(const QString &path);

private:
    void reload();

    QFileSystemWatcher m_watcher;
    QString m_configPath;
    double m_alpha = 0.85;
    QString m_style = QStringLiteral("blur");
};

} // namespace Win11Swipe

/*
    win11swipe — live card visuals for the switcher QML.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "visuals.h"

#include "gestureconfig.h"

#include <kwin/core/region.h>

#include <kwindoweffects.h>

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QVariant>
#include <QWindow>

namespace Win11Swipe
{

Visuals::Visuals(QObject *parent)
    : QObject(parent)
{
    static const bool metatypesRegistered = []() {
        qRegisterMetaType<KWin::RegionF>("KWin::RegionF");
        return true;
    }();
    Q_UNUSED(metatypesRegistered);

    m_configPath = gestureConfigPath();
    reload();
    m_watcher.addPath(m_configPath);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged,
            this, &Visuals::onConfigFileChanged);
}

Visuals::~Visuals() = default;

void Visuals::onConfigFileChanged(const QString &path)
{
    Q_UNUSED(path);
    reload();
    // Editors that rewrite the file via a rename drop the inode watch;
    // re-add the path so further edits are still picked up.
    if (!m_watcher.files().contains(m_configPath)) {
        m_watcher.addPath(m_configPath);
    }
}

void Visuals::reload()
{
    const GestureConfig cfg = loadGestureConfig();
    const bool blurStyle = (cfg.cardStyle == QLatin1StringView("blur"));
    // "blur" = frosted/acrylic emulation (grain texture + sheen),
    // "transparent" = clean see-through card. A true backdrop blur is
    // not available for compositor-internal windows (and the blur effect
    // is not even installed on this machine). An explicit card_alpha
    // from the settings GUI overrides the style-derived default opacity.
    const QString style = blurStyle ? QStringLiteral("blur")
                                    : QStringLiteral("transparent");
    const double alpha = cfg.cardAlpha > 0 ? cfg.cardAlpha
                                           : (blurStyle ? 0.85 : 0.6);
    const bool changed = qAbs(m_alpha - alpha) > 1e-9 || m_style != style;
    m_alpha = alpha;
    m_style = style;
    if (changed) {
        emit visualsChanged();
    }
}

void Visuals::setBlurBehind(QObject *window, bool enabled, int cornerRadius)
{
    auto *win = qobject_cast<QWindow *>(window);
    if (!win) {
        return;
    }

    // The blur region is relative to the window's top-left corner.
    const QRect rect(0, 0, win->width(), win->height());
    const int r = qBound(0, cornerRadius, qMin(rect.width(), rect.height()) / 2);
    // Rasterize the rounded card shape so the blur follows the corners
    // exactly: cutting corner squares left sharp, un-blurred slivers
    // between the rounded arc and the square corner.
    QRegion region;
    {
        QImage img(rect.size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(QRectF(rect), r, r);
        p.fillPath(path, QColor(255, 255, 255, 255));
        p.end();
        // Run-length extraction of the opaque pixels.
        for (int y = 0; y < rect.height(); ++y) {
            const uchar *line = img.constScanLine(y);
            int x = 0;
            while (x < rect.width()) {
                if (line[4 * x + 3] > 127) {
                    int x2 = x + 1;
                    while (x2 < rect.width() && line[4 * x2 + 3] > 127) {
                        ++x2;
                    }
                    region += QRegion(x, y, x2 - x, 1);
                    x = x2;
                } else {
                    ++x;
                }
            }
        }
    }
    // Let KWin's own in-process implementation set the "kwin_blur"
    // property: the value type must match whatever this KWin build's
    // BlurEffect expects (QRegion in the 6.8-era code, RegionF on
    // master), and enableBlurBehind() always matches by construction.
    // The BlurEffect picks the property change up itself (verified
    // live); no manual refresh is needed.
    KWindowEffects::enableBlurBehind(win, enabled, region);
}

} // namespace Win11Swipe

/*
    Windows 10/11 style window switcher for KWin (Plasma 6).

    A centered, translucent 2D grid of window thumbnails modelled after the
    Windows 10/11 Alt+Tab experience:

      - rounded tiles with the live window thumbnail plus an app icon and
        window title header bar,
      - an accent-colored selection ring that moves with the highlight,
      - a near-square, responsive grid (single strip for a few windows,
        growing to multiple rows),
      - Left/Right/Up/Down arrow navigation with non-wrapping edges,
        Enter to activate, click to activate.

    Designed to be driven by the win11swipe KWin plugin: a 3-finger
    horizontal touchpad swipe opens this switcher, further swiping moves
    the selection in 2D (the plugin injects the arrow keys) and lifting
    the fingers commits the highlighted window.

    Layout inspiration: the Windows 10/11 Alt+Tab grid and
    lwouis/alt-tab-macos presentation (behavior reference only).

    SPDX-License-Identifier: GPL-3.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import org.kde.plasma.components as PlasmaComponents3
import org.kde.kwin as KWin
import org.kde.kirigami as Kirigami
// Live card visuals: C++ singleton registered by the win11swipe plugin
// (org.kde.win11swipe 1.0, type "Visuals"), backed by the config watcher.
// File-based singletons proved unresolvable/stale in every QML environment
// here and failed silently; a registered type with notify signals updates
// the card on every save, live.
import org.kde.win11swipe 1.0

KWin.TabBoxSwitcher {
    id: tabBox

    Instantiator {
        active: tabBox.visible

        delegate: Window {
            id: switcherWindow

            // Plain frameless top-level window: fully transparent corners,
            // no dialog background panel, no padding — the rounded card
            // below IS the container (gray outline included).
            visible: true
            color: "transparent"
            flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.BypassWindowManagerHint

            // Stock KWin blur behind the card, via the plugin's in-process
            // hook (see Visuals::setBlurBehind). Only on show/resize —
            // never on selection changes or per frame.
            onVisibleChanged:
                Visuals.setBlurBehind(switcherWindow, visible,
                                      Math.round(card.radius))
            onWidthChanged:
                if (visible) Visuals.setBlurBehind(switcherWindow, true,
                                                   Math.round(card.radius))
            onHeightChanged:
                if (visible) Visuals.setBlurBehind(switcherWindow, true,
                                                   Math.round(card.radius))

            x: tabBox.screenGeometry.x + Math.round((tabBox.screenGeometry.width - root.cardWidth) / 2)
            y: tabBox.screenGeometry.y + Math.round((tabBox.screenGeometry.height - root.cardHeight) / 2)
            width: root.cardWidth
            height: root.cardHeight

            FocusScope {
                id: root

                focus: true



                // ------------------------------------------------------------
                // Grid geometry
                // ------------------------------------------------------------

                // NOTE: QAbstractItemModel has no `count` property — the
                // window count must come from the GridView (0 while the
                // model is not attached yet).
                readonly property int windowCount: grid.count

                // Guard against an (temporarily) empty screenGeometry so a
                // bad first evaluation can never collapse the whole layout.
                readonly property int maxCardWidth: tabBox.screenGeometry.width > 1
                    ? Math.round(tabBox.screenGeometry.width * 0.9) : 1920
                readonly property int maxCardHeight: tabBox.screenGeometry.height > 1
                    ? Math.round(tabBox.screenGeometry.height * 0.8) : 1080

                readonly property int cardPadding: Math.round(Kirigami.Units.gridUnit * 1.25)
                readonly property int tileSpacing: Math.round(Kirigami.Units.gridUnit * 0.75)
                readonly property int captionHeight: Math.round(Kirigami.Units.gridUnit * 1.4)
                readonly property int thumbRadius: Math.round(Kirigami.Units.gridUnit * 0.4)

                readonly property int minTileWidth: Math.round(Kirigami.Units.gridUnit * 10)
                readonly property int baseTileWidth: Math.round(Kirigami.Units.gridUnit * 15)

                // Windows-like column count: a single strip for a handful of
                // windows, slightly-wider-than-tall near-square grids for
                // medium counts, and a hard cap of 6 columns when many
                // windows are open. Always clamped to what fits on screen.
                readonly property int columns: {
                    if (windowCount <= 0) {
                        return 1;
                    }
                    const byWidth = Math.max(1, Math.floor(
                        (maxCardWidth - 2 * cardPadding + tileSpacing) / (minTileWidth + tileSpacing)));
                    let wanted;
                    if (windowCount <= 5) {
                        wanted = windowCount;
                    } else if (windowCount <= 12) {
                        wanted = Math.ceil(Math.sqrt(windowCount * 1.5));
                    } else {
                        wanted = 6;
                    }
                    return Math.max(1, Math.min(wanted, byWidth, windowCount));
                }
                readonly property int rows: Math.ceil(windowCount / columns)

                // Shrink tiles uniformly until the whole grid fits the card.
                readonly property real fitScale: {
                    if (windowCount <= 0) {
                        return 1;
                    }
                    const gridWidth = columns * (baseTileWidth + tileSpacing);
                    const gridHeight = rows * (Math.round(baseTileWidth * 9 / 16) + captionHeight + tileSpacing);
                    const availWidth = maxCardWidth - 2 * cardPadding;
                    const availHeight = maxCardHeight - 2 * cardPadding;
                    if (availWidth <= 0 || availHeight <= 0) {
                        return 1;
                    }
                    return Math.min(1, availWidth / gridWidth, availHeight / gridHeight);
                }

                readonly property int thumbWidth: Math.round(baseTileWidth * fitScale)
                readonly property int thumbHeight: Math.round(thumbWidth * 9 / 16)
                readonly property int cellWidth: thumbWidth + tileSpacing
                readonly property int cellHeight: thumbHeight + captionHeight
                                                  + Math.round(tileSpacing / 3)
                readonly property int gridWidth: columns * cellWidth
                readonly property int gridHeight: rows * cellHeight

                readonly property int cardWidth: gridWidth + 2 * cardPadding
                readonly property int cardHeight: gridHeight + 2 * cardPadding

                width: cardWidth
                height: cardHeight

                // ------------------------------------------------------------
                // Backdrop card (translucent, system-themed, rounded)
                // ------------------------------------------------------------

                Rectangle {
                    id: card
                    anchors.fill: parent
                    radius: Math.round(Kirigami.Units.gridUnit * 0.9)
                    // Fixed neutral panel color: the card must read as a
                    // distinct container on ANY desktop/theme (a theme-
                    // colored card vanished into dark desktops). Opacity
                    // comes from the settings GUI via the visuals singleton.
                    // blur = slightly lighter frosted acrylic tint,
                    // transparent = deeper clean panel.
                    color: Visuals.cardStyle === "blur"
                           ? Qt.rgba(0.11, 0.12, 0.145, Visuals.cardAlpha)
                           : Qt.rgba(0.09, 0.10, 0.12, Visuals.cardAlpha)
                    // The style picks the finish, independently of opacity:
                    // "blur" = frosted (grain + stronger sheen + brighter
                    // edge), "transparent" = clean see-through.
                    border.color: Qt.rgba(1, 1, 1,
                                          Visuals.cardStyle === "blur" ? 0.36 : 0.18)
                    border.width: 1

                    // Subtle top-light gradient for the acrylic feel. A
                    // single gradient fill — no shader, no texture, no extra
                    // render pass (performance-cheap by construction).
                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        gradient: Gradient {
                            GradientStop {
                                position: 0.0
                                color: Qt.rgba(1, 1, 1,
                                               Visuals.cardStyle === "blur" ? 0.16 : 0.05)
                            }
                            GradientStop { position: 0.35; color: Qt.rgba(1, 1, 1, 0.0) }
                        }
                    }

                    // NOTE: deliberately no noise texture here. A
                    // stretched noise image read as TV static on the dark
                    // panel and was rejected. The blur style reads as
                    // frosted acrylic through the lighter panel tint, the
                    // stronger top sheen and the brighter edge instead.
                }

                // ------------------------------------------------------------
                // The thumbnail grid
                // ------------------------------------------------------------

                GridView {
                    id: grid

                    x: root.cardPadding
                    y: root.cardPadding
                    width: root.gridWidth
                    height: root.gridHeight

                    // GridView positions delegates by THESE cell metrics.
                    cellWidth: root.cellWidth
                    cellHeight: root.cellHeight

                    model: tabBox.model
                    currentIndex: tabBox.currentIndex

                    // Windows does not wrap the selection at the edges.
                    keyNavigationWraps: false
                    highlightMoveDuration: 50
                    clip: true

                    delegate: MouseArea {
                        id: tile

                        width: root.cellWidth
                        height: root.cellHeight
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked: tabBox.model.activate(index)

                        Accessible.name: model.caption
                        Accessible.role: Accessible.ListItem

                        // Stock thumbnail_grid arrangement: bare rounded
                        // thumbnails with the app icon + caption BELOW them —
                        // no container box around the preview.
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: Math.round(root.tileSpacing / 3)

                            // Rounded thumbnail.
                            Item {
                                id: thumbBox
                                Layout.fillWidth: true
                                Layout.preferredHeight: root.thumbHeight

                                // Stock-style cell highlight: a tinted
                                // rounded fill behind the thumbnail when
                                // selected (plus a faint hover tint), not
                                // just the outline ring.
                                Rectangle {
                                    anchors.fill: parent
                                    radius: root.thumbRadius
                                    color: grid.currentIndex === index
                                           ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                     Kirigami.Theme.highlightColor.g,
                                                     Kirigami.Theme.highlightColor.b,
                                                     0.25)
                                           : (tile.containsMouse
                                              ? Qt.rgba(1, 1, 1, 0.06)
                                              : "transparent")
                                }

                                Item {
                                    id: thumbSource
                                    anchors.fill: parent

                                    // KWin.WindowThumbnail needs a container
                                    // item, otherwise it is drawn at the size
                                    // of its parent.
                                    KWin.WindowThumbnail {
                                        anchors.fill: parent
                                        wId: windowId
                                    }
                                }

                                // NOTE: no OpacityMask here — Qt 6.12
                                // removed it (QtQuick.Effects exports only
                                // internal types in this build) and using it
                                // kills the QML engine silently. Thumbnails
                                // keep square corners like the stock grid;
                                // rounding would need a ShaderEffect.

                                // Selection ring hugs the thumbnail (stock
                                // look), drawn on top to stay crisp.
                                Rectangle {
                                    anchors.fill: parent
                                    radius: root.thumbRadius
                                    color: "transparent"
                                    border.color: Kirigami.Theme.highlightColor
                                    border.width: Math.max(2, Math.round(Kirigami.Units.gridUnit * 0.125))
                                    visible: grid.currentIndex === index
                                }

                                // App icon overlapping the bottom-center
                                // edge of the thumbnail (stock grid look),
                                // at the stock size: iconSizes.huge.
                                Kirigami.Icon {
                                    width: Kirigami.Units.iconSizes.huge
                                    height: Kirigami.Units.iconSizes.huge
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.verticalCenter: parent.bottom
                                    anchors.verticalCenterOffset:
                                        -Math.round(Kirigami.Units.iconSizes.huge / 4)
                                    source: model.icon
                                }
                            }

                            // Caption below the thumbnail: title only,
                            // centre-justified (the app icon lives on the
                            // thumbnail edge).
                            PlasmaComponents3.Label {
                                Layout.fillWidth: true
                                Layout.preferredHeight: root.captionHeight
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                color: Qt.rgba(0.88, 0.90, 0.92, 1)
                                text: model.caption
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                        }
                    }

                    // No GridView highlight: the selection ring is drawn by
                    // the delegate itself (GridView.isCurrentItem).
                    highlight: null

                    onCurrentIndexChanged: tabBox.currentIndex = currentIndex
                }

                // Empty state.
                Text {
                    anchors.centerIn: parent
                    visible: root.windowCount === 0
                    text: i18ndc("kwin", "@info:placeholder no entries in the task switcher", "No open windows")
                    color: Kirigami.Theme.disabledTextColor
                }

                // ------------------------------------------------------------
                // Keyboard navigation: 2D, non-wrapping, Windows-style
                // ------------------------------------------------------------

                function moveSelection(dx, dy) {
                    if (windowCount === 0) {
                        return;
                    }
                    const cols = columns;
                    const rowCount = rows;
                    let idx = tabBox.currentIndex;
                    if (idx < 0 || idx >= windowCount) {
                        idx = 0;
                    }
                    let row = Math.floor(idx / cols);
                    let col = idx % cols;
                    // Clamp at the grid edges — never wrap around.
                    row = Math.min(rowCount - 1, Math.max(0, row + dy));
                    col = Math.min(cols - 1, Math.max(0, col + dx));
                    let target = row * cols + col;
                    // The last row may be ragged: clamp to the last window.
                    if (target >= windowCount) {
                        target = windowCount - 1;
                    }
                    tabBox.currentIndex = target;
                }

                Keys.onPressed: {
                    switch (event.key) {
                    case Qt.Key_Left:
                        root.moveSelection(-1, 0);
                        event.accepted = true;
                        break;
                    case Qt.Key_Right:
                        root.moveSelection(1, 0);
                        event.accepted = true;
                        break;
                    case Qt.Key_Up:
                        root.moveSelection(0, -1);
                        event.accepted = true;
                        break;
                    case Qt.Key_Down:
                        root.moveSelection(0, 1);
                        event.accepted = true;
                        break;
                    case Qt.Key_Return:
                    case Qt.Key_Enter:
                        if (windowCount > 0) {
                            tabBox.model.activate(grid.currentIndex);
                        }
                        event.accepted = true;
                        break;
                    default:
                        break;
                    }
                }
            } // mainItem: FocusScope

        } // delegate: Window
    } // Instantiator
} // KWin.TabBoxSwitcher

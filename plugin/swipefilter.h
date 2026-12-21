/*
    win11swipe — the 3-finger swipe gesture engine.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <kwin/input.h>

#include <QElapsedTimer>
#include <kwin/input_event.h>

#include "gestureconfig.h"

#include <QPointF>
#include <QVector>

#include <QPointer>
#include <QVector>
#include <cstdint>
#include <memory>

namespace Win11Swipe
{

/**
 * Input filter that turns a 3-finger horizontal touchpad swipe into the
 * Windows 10/11 Alt+Tab experience inside KWin.
 *
 * Installed at InputFilterOrder::TabBox, i.e. ahead of KWin's
 * GlobalShortcutFilter (which feeds the built-in virtual-desktop swipe
 * gestures to the gesture recognizer) and ahead of the effects system.
 * While a 3-finger gesture is being evaluated its events are swallowed, so
 * the built-in 3-finger horizontal desktop swipe never sees them. Gestures
 * that turn out to be vertical are replayed into KWin's gesture recognizer
 * through GlobalShortcutsManager, so the native 3-finger up/down gestures
 * keep working unchanged. Gestures with 4+ fingers are passed through
 * untouched.
 *
 * Behavior model, conceptually ported from lwouis/alt-tab-macos
 * (src/logic/events/TrackpadEvents.swift) — macOS input/UI plumbing only,
 * none of it is used here:
 *
 *  1. Trigger & wrong-direction rejection: horizontal intent must pass a
 *     deadzone; if vertical travel dominates past wrong_direction_max the
 *     gesture is rejected and handed back to KWin.
 *  2. Finger-count lockdown: once a gesture involves 4+ fingers, the
 *     3-finger trigger stays off until the gesture ends cleanly (all
 *     fingers lifted), preventing accidental switches when 4-finger
 *     swipes are lifted unevenly.
 *  3. Smooth 2D stepping: independent X/Y accumulators in grid mode; each
 *     crossed step threshold emits one arrow key and subtracts only that
 *     axis, so diagonal drags step both axes. Selection stays at grid
 *     edges (the QML switcher does not wrap).
 *  4. Lift-to-commit: releasing the fingers releases the synthetic
 *     activation modifier, which makes KWin's TabBox accept the
 *     highlighted window exactly like real Alt+Tab. An interrupted
 *     gesture aborts the switcher without switching.
 */
class SwipeFilter : public KWin::InputEventFilter
{
public:
    SwipeFilter(const GestureConfig &config, std::uint32_t modifierScanCode);
    ~SwipeFilter() override;

    void setConfig(const GestureConfig &config);

    bool swipeGestureBegin(KWin::PointerSwipeGestureBeginEvent *event) override;
    bool swipeGestureUpdate(KWin::PointerSwipeGestureUpdateEvent *event) override;
    bool swipeGestureEnd(KWin::PointerSwipeGestureEndEvent *event) override;
    bool swipeGestureCancelled(KWin::PointerSwipeGestureCancelEvent *event) override;

private:
    enum class State {
        Idle,         ///< not tracking a 3-finger gesture
        Tracking,     ///< 3 fingers down, intent not decided yet
        VerticalPass, ///< vertical intent won; events flow to KWin's recognizer
        GridMode,     ///< horizontal intent won; switcher open and navigated
    };

    void resetGesture();
    void openSwitcher();
    void restoreFocus();
    void commitSwitcher();
    void abortSwitcher();
    void stepGrid(const QPointF &delta);

    GestureConfig m_config;
    std::uint32_t m_modifierScanCode;

    State m_state = State::Idle;
    bool m_fingerLockout = false; ///< 4+ fingers seen; trigger off until a clean end
    bool m_modifierHeld = false;  ///< synthetic activation modifier currently held
    QElapsedTimer m_openTimer;    ///< grab-safe stepping guard after openSwitcher
    QPointer<KWin::Window> m_prevWindow; ///< window to re-focus after TabBox open
    QVector<QMetaObject::Connection> m_minConn; ///< minimizedChanged guards for the open gesture
    bool m_commitDone = false; ///< commit/abort happened: stop focus restores
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true); ///< timer lifetime guard

    QPointF m_accum;          ///< swipe accumulation while tracking
    QVector<QPointF> m_buffer; ///< buffered updates, replayed if the gesture is not hijacked
    QPointF m_gridAccum;      ///< per-axis grid stepping accumulators
};

} // namespace Win11Swipe

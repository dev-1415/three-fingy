/*
    win11swipe — the 3-finger swipe gesture engine.

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "swipefilter.h"

#include "keyinject.h"

#include <kwin/effect/effecthandler.h>
#include <kwin/effect/effectwindow.h>
#include <kwin/globalshortcuts.h>
#include <kwin/keyboard_input.h>
#include <kwin/window.h>
#include <kwin/workspace.h>

#include <QObject>

#include <QElapsedTimer>
#include <QTimer>
#include <QLoggingCategory>

#include <cmath>

Q_LOGGING_CATEGORY(lcSwipeFilter, "win11swipe.gesture")

namespace Win11Swipe
{

SwipeFilter::SwipeFilter(const GestureConfig &config, std::uint32_t modifierScanCode)
    : KWin::InputEventFilter(KWin::InputFilterOrder::TabBox)
    , m_config(config)
    , m_modifierScanCode(modifierScanCode)
{
}

SwipeFilter::~SwipeFilter()
{
    // Invalidate pending focus-restore timers (the filter is not a
    // QObject, so they cannot be cancelled via context destruction).
    if (m_alive) {
        *m_alive = false;
    }
}

void SwipeFilter::setConfig(const GestureConfig &config)
{
    m_config = config;
}

bool SwipeFilter::swipeGestureBegin(KWin::PointerSwipeGestureBeginEvent *event)
{
    const int fingers = event->fingerCount;

    if (fingers >= 4) {
        // Finger-count lockdown (alt-tab-macos "session lockdown" rule):
        // once 4+ fingers are involved, the 3-finger trigger stays off
        // until the gesture ends cleanly. This prevents a 4-finger desktop
        // swipe that is lifted unevenly (4 -> 3 fingers still on the pad)
        // from accidentally opening the switcher.
        m_fingerLockout = true;
        resetGesture();
        return false; // native 4-finger gestures (desktop switching) keep working
    }

    if (fingers == 3 && !m_fingerLockout) {
        m_state = State::Tracking;
        m_accum = QPointF();
        m_buffer.clear();
        return true; // swallow until the intent is decided
    }

    // 1-2 fingers, or a 3-finger gesture during lockdown: native handling.
    return false;
}

bool SwipeFilter::swipeGestureUpdate(KWin::PointerSwipeGestureUpdateEvent *event)
{
    switch (m_state) {
    case State::Idle:
        return false;

    case State::Tracking: {
        m_accum += event->delta * m_config.sensitivity;
        m_buffer.append(event->delta);

        const double ax = std::abs(m_accum.x());
        const double ay = std::abs(m_accum.y());

        if (ay >= m_config.wrongDirectionMax && ay > ax) {
            // Vertical intent wins: fire the mapped action and consume the
            // remainder of the gesture so nothing reaches KWin's
            // recognizer. Replaying vertical gestures into the recognizer
            // is NOT possible here: KWin 6.8.4-2.1 does not export
            // GlobalShortcutsManager::processSwipe* from libkwin, and the
            // lazy symbol lookup on first call aborts the compositor
            // mid-swipe. Native pass-through is unsafe as well (the
            // global-shortcut filter's remembered finger count is stale
            // after our swallow, and 4-contact vertical swipes partially
            // activate the Overview effect, which SIGSEGVs some builds).
            // Mapped actions instead: up = Overview (Meta+W shortcut,
            // proven stable via full activation), down = Show Desktop
            // (direct workspace toggle, deterministic).
            if (m_accum.y() > 0) {
                // Down swipe: Show Desktop toggle (direct, deterministic).
                if (auto *ws = KWin::workspace()) {
                    ws->setShowingDesktop(!ws->showingDesktop());
                }
            }
            // Up swipe: intentionally no action (user request — the former
            // Overview mapping was removed).
            m_state = State::VerticalPass;
            qCDebug(lcSwipeFilter) << "vertical intent:" << (m_accum.y() > 0 ? "show desktop" : "no action");
            return true;
        }

        if (ax >= m_config.deadzone && ax > ay) {
            // Horizontal intent wins: open the Windows-style switcher and
            // lock into grid mode. From here on the gesture navigates the
            // grid instead of switching virtual desktops.
            openSwitcher();
            m_gridAccum = QPointF();
            m_state = State::GridMode;
            qCDebug(lcSwipeFilter) << "horizontal intent: opening window switcher";
            return true;
        }

        // Undecided: keep buffering (replayable) and swallowing.
        return true;
    }

    case State::VerticalPass:
        // Vertical intent decided: consume the remainder of the gesture
        // silently (see the vertical-win comment above).
        return true;

    case State::GridMode:
        // Grab-safe guard: the TabBox grab is established a few ms after
        // openSwitcher() (the shortcut action fires via a queued
        // connection). Stepping before that would leak arrow keys to the
        // focused application — i.e. focus changing before the user lifts
        // their fingers. Skip stepping during the first 150 ms.
        if (m_openTimer.elapsed() < 150) {
            return true;
        }
        stepGrid(event->delta);
        return true;
    }

    return false;
}

bool SwipeFilter::swipeGestureEnd(KWin::PointerSwipeGestureEndEvent *event)
{
    switch (m_state) {
    case State::Idle:
        // A gesture we passed through (e.g. 4 fingers) ended cleanly:
        // release the finger-count lockdown.
        m_fingerLockout = false;
        return false;

    case State::Tracking:
        // The gesture ended before any intent was decided (a tiny swipe):
        // swallow it. Replaying it into KWin's recognizer is not possible
        // on this KWin build (see the vertical-win comment); a tiny swipe
        // would not have triggered anything natively either.
        resetGesture();
        return true;

    case State::VerticalPass:
        resetGesture();
        return true;

    case State::GridMode:
        // Fingers lifted: commit the highlighted window. Releasing the
        // synthetic activation modifier makes TabBox accept the current
        // selection — the same mechanism real Alt+Tab uses.
        commitSwitcher();
        resetGesture();
        qCDebug(lcSwipeFilter) << "gesture ended: committed switcher selection";
        return true;
    }

    return false;
}

bool SwipeFilter::swipeGestureCancelled(KWin::PointerSwipeGestureCancelEvent *event)
{
    switch (m_state) {
    case State::Idle:
        // A cancelled end is not a clean end: keep the finger-count
        // lockdown in place (e.g. a 4-finger gesture that devolved into
        // 3 fingers must not arm the trigger).
        return false;

    case State::Tracking:
        resetGesture();
        return true;

    case State::VerticalPass:
        resetGesture();
        return true;

    case State::GridMode:
        // The gesture was interrupted (e.g. the finger count changed
        // mid-swipe). Abort the switcher without activating anything,
        // mirroring Windows behavior for interrupted gestures.
        abortSwitcher();
        resetGesture();
        qCDebug(lcSwipeFilter) << "gesture cancelled: aborted switcher";
        return true;
    }

    return false;
}

void SwipeFilter::resetGesture()
{
    m_commitDone = false;
    m_state = State::Idle;
    m_accum = QPointF();
    m_buffer.clear();
    m_gridAccum = QPointF();
    m_prevWindow = nullptr;
}

void SwipeFilter::openSwitcher()
{
    // Emulate holding the activation modifier (Alt, or Meta on Meta+Tab
    // setups) and tapping Tab — the exact production path a real Alt+Tab
    // takes: the modifier press updates KWin's XKB modifier state, the Tab
    // press matches the "Walk Through Windows" global shortcut, which
    // opens the TabBox and grabs keyboard input. The Tab release passes
    // through the grabbed TabBox without closing it (the modifier is still
    // held), keeping XKB bookkeeping tidy.
    m_openTimer.start();
    const std::shared_ptr<bool> alive = m_alive;
    // KWin's TabBox activates the highlighted window when it opens
    // (TabBox::startKDEWalkThroughWindows -> activateWindow). The user
    // asked for focus to stay put until commit, so remember the
    // previously active window and re-activate it (queued, i.e. after the
    // TabBox open processing) right after opening. Per-step navigation
    // never activates anything (the QML drives the highlight).
    m_prevWindow = KWin::workspace() ? KWin::workspace()->activeWindow() : nullptr;
    if (!m_prevWindow && KWin::effects) {
        // On the desktop no client window holds focus, so there would be
        // nothing to restore and the TabBox open-time activation would
        // leave the first window of the list focused — focus must stay on
        // the desktop until commit. Remember the desktop window instead.
        for (KWin::EffectWindow *ew : KWin::effects->stackingOrder()) {
            KWin::Window *w = ew ? ew->window() : nullptr;
            if (w && w->isDesktop()) {
                m_prevWindow = w;
                break;
            }
        }
    }
    injectKey(m_modifierScanCode, KWin::KeyboardKeyState::Pressed);
    m_modifierHeld = true;
    injectKey(KeyTab, KWin::KeyboardKeyState::Pressed);
    injectKey(KeyTab, KWin::KeyboardKeyState::Released);
    // Queued so it runs after the TabBox open processing (which activates
    // its highlighted window); restores focus to the pre-switcher window.
    // Staggered retries: the open-time activation may land after the first
    // restore, so re-assert a few times. Idempotent — same target.
    for (const QMetaObject::Connection &c : m_minConn) {
        QObject::disconnect(c);
    }
    m_minConn.clear();
    if (KWin::workspace()) {
        // Event-driven guard: the moment any window gets un-minimized
        // while the switcher is open (KWin's stock open-time activation
        // does exactly that to the highlighted window), re-minimize it
        // immediately. Snapshot lists miss windows whose state changed
        // before this open; the signal never does.
        const QList<KWin::Window *> all = KWin::workspace()->windows();
        for (KWin::Window *w : all) {
            if (!w) {
                continue;
            }
            m_minConn.append(QObject::connect(w, &KWin::Window::minimizedChanged,
                                     [this, alive, w]() {
                                         if (!*alive || m_commitDone
                                             || !m_modifierHeld || !w
                                             || w->isMinimized()) {
                                             return;
                                         }
                                         w->setMinimized(true);
                                     }));
        }
    }

    // Retries span the TabBox open-time activation (~150 ms after open):
    // the focus restore must land after it.
    QTimer::singleShot(0, [this, alive]() { if (*alive) restoreFocus(); });
    QTimer::singleShot(40, [this, alive]() { if (*alive) restoreFocus(); });
    QTimer::singleShot(90, [this, alive]() { if (*alive) restoreFocus(); });
    QTimer::singleShot(150, [this, alive]() { if (*alive) restoreFocus(); });
    QTimer::singleShot(250, [this, alive]() { if (*alive) restoreFocus(); });
    QTimer::singleShot(400, [this, alive]() { if (*alive) restoreFocus(); });
}

void SwipeFilter::restoreFocus()
{
    // After a commit/abort the selection stands: pending restores would
    // otherwise re-activate the old window and cancel the commit (this
    // is why lifting fast never restored the chosen window).
    if (m_commitDone || !m_prevWindow || !KWin::workspace()) {
        return;
    }

    // Never restore to a minimized window: activating it would un-minimize
    // it (exactly the disturbance the user reported).
    if (m_prevWindow->isMinimized()) {
        qCWarning(lcSwipeFilter) << "skipping focus restore: target minimized";
        m_prevWindow = nullptr;
        return;
    }
    // Never restore to ephemeral window types: activating an applet
    // popup / OSD / menu during the TabBox grab raced with their
    // destruction and crashed KWin (core dump at type 18 = AppletPopup).
    // Only stable window types are restorable; anything else falls back
    // to "no restore" (logged) instead of risking the compositor.
    switch (m_prevWindow->windowType()) {
    case KWin::WindowType::Normal:
    case KWin::WindowType::Desktop:
    case KWin::WindowType::Dialog:
    case KWin::WindowType::Utility:
        break;
    default:
        qCWarning(lcSwipeFilter) << "skipping focus restore: ephemeral type"
                                 << int(m_prevWindow->windowType());
        m_prevWindow = nullptr;
        return;
    }
    KWin::workspace()->activateWindow(m_prevWindow);
}

void SwipeFilter::commitSwitcher()
{
    if (!m_modifierHeld) {
        return;
    }
    m_commitDone = true;
    // Clear the held-modifier flag BEFORE the release injection: the
    // release makes TabBox accept() and activate the target synchronously,
    // and the un-minimize guard must not treat that commit-induced
    // un-minimize as a mid-gesture theft (it would re-minimize the
    // window the user just committed to).
    m_modifierHeld = false;
    injectKey(m_modifierScanCode, KWin::KeyboardKeyState::Released);
    // TabBox::modifiersReleased() now sees the activation modifier gone and
    // calls accept(): the highlighted window is activated and the switcher
    // closes. The release event then flows on to the focused surface, just
    // like a real modifier release.
}

void SwipeFilter::abortSwitcher()
{
    m_commitDone = true;
    // Escape closes the grabbed TabBox without activating anything
    // (TabBox::keyPress -> close(abort)). Do this before releasing the
    // modifier, otherwise the release would commit the selection.
    injectKey(KeyEsc, KWin::KeyboardKeyState::Pressed);
    injectKey(KeyEsc, KWin::KeyboardKeyState::Released);
    if (m_modifierHeld) {
        injectKey(m_modifierScanCode, KWin::KeyboardKeyState::Released);
        m_modifierHeld = false;
    }
}

void SwipeFilter::stepGrid(const QPointF &delta)
{
    m_gridAccum += delta * m_config.sensitivity;

    // Independent X stepping: each crossed threshold emits one arrow key
    // and subtracts only the horizontal accumulator, so vertical motion
    // never consumes horizontal steps (and vice versa). Diagonal drags
    // naturally step both axes within the same update.
    //
    // Every press MUST be followed by its release: without it KWin's
    // KeyboardRepeat latches onto the still-"pressed" key and keeps
    // re-firing it into whatever window has focus (terminals flood with
    // escape sequences after a commit), and XKB is left believing the key
    // is held.
    while (std::abs(m_gridAccum.x()) >= m_config.stepX) {
        const bool right = m_gridAccum.x() > 0;
        injectKey(right ? KeyRight : KeyLeft, KWin::KeyboardKeyState::Pressed);
        injectKey(right ? KeyRight : KeyLeft, KWin::KeyboardKeyState::Released);
        m_gridAccum.setX(m_gridAccum.x() - (right ? m_config.stepX : -m_config.stepX));
    }

    while (std::abs(m_gridAccum.y()) >= m_config.stepY) {
        const bool down = m_gridAccum.y() > 0;
        injectKey(down ? KeyDown : KeyUp, KWin::KeyboardKeyState::Pressed);
        injectKey(down ? KeyDown : KeyUp, KWin::KeyboardKeyState::Released);
        m_gridAccum.setY(m_gridAccum.y() - (down ? m_config.stepY : -m_config.stepY));
    }
}

} // namespace Win11Swipe

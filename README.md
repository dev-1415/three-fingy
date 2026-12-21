# three-fingy — Windows 10/11 3-finger swipe window switcher for KWin

Replicates the **Windows 10/11 three-finger horizontal touchpad swipe** on
KDE Plasma 6 (Wayland) — built and tested on CachyOS/Arch, KWin 6.8.

- **3-finger horizontal swipe** opens a Windows-style **2D thumbnail grid**
  window switcher (instead of switching virtual desktops).
- While keeping all three fingers on the touchpad, moving **left / right /
  up / down / diagonally** navigates the grid — the mouse cursor never moves.
- **Lifting the fingers commits** and focuses the highlighted window;
  interrupting a swipe (finger count changes) **aborts** without switching,
  like Windows. Focus never changes before the lift.
- **3-finger down swipe** toggles Show Desktop; **3-finger up swipe** is a
  no-op (deliberate). **4-finger gestures** (desktop switching etc.) pass
  through to KWin untouched.
- The switcher card sits on a **real KWin backdrop blur**: the plugin asks
  KWin's own blur effect for a rounded region behind the switcher window
  (in-process `KWindowEffects::enableBlurBehind`), so the desktop behind the
  card is genuinely blurred, clipped to the card's rounded shape.
- A per-user **settings app** ("Three fingy gesture Windows 10/11") exposes
  every knob; gesture values and card opacity/style apply **live**, no
  restarts.

## At a glance

Windows-10/11-style switcher, replicated tile-for-tile in the stock KDE
arrangement — bare rounded thumbnails, app icon on the thumbnail edge,
centred title, selection ring — on a genuinely blurred desktop:

| `blur` (frosted sheen + edge light) | `transparent` (clean see-through) |
|:---:|:---:|
| ![switcher in blur style](docs/screenshots/switcher-blur.png) | ![switcher in transparent style](docs/screenshots/switcher-transparent.png) |

The whole gesture vocabulary on one sheet:

![Gesture cheat-sheet: trigger, navigate, commit, show desktop, native 4-finger](docs/screenshots/gestures.svg)

## Components

| # | Component | What it is | Where it goes |
|---|-----------|------------|---------------|
| 1 | `win11swipe` KWin plugin | C++ `KWin::Plugin` with an `InputEventFilter` state machine (gesture → switcher), a `Visuals` QML singleton (live card settings), and the blur-region hook | `/usr/lib/qt6/plugins/kwin/plugins/win11swipe.so` |
| 2 | `win11_grid` window switcher | QML KPackage: Windows-style grid, stock-style tiles | `~/.local/share/kwin/tabbox/win11_grid/` |
| 3 | `win11swipe-settings` | Standalone Qt Widgets settings window | `~/.local/bin/win11swipe-settings` + menu entry |

Plus `scripts/install.sh`, `scripts/uninstall.sh`, a pacman hook that
rebuilds the plugin after `kwin` upgrades (`packaging/`), and
`scripts/test-swipe.py` (deterministic gesture injector for testing).

## How it works

### Gesture engine (plugin/)

`SwipeFilter` installs an `InputEventFilter` at weight `Order::TabBox` —
ahead of KWin's global-shortcut filter — so every 3-finger gesture is
decided by us:

```
                swipeGestureBegin(fingerCount)
                          │
          ┌───────────────┼────────────────────┐
     4+ fingers        3 fingers            1–2 fingers
          │               │                      │
  finger lockdown,   start Tracking,       pass through
  pass through       swallow + buffer      (native)
  (native 4-finger)        │
                          ▼
                accumulate (dx, dy)
                          │
        ┌─────────────────┼─────────────────┐
 |dy| ≥ wrong_direction_max and |dy| > |dx|   |dx| ≥ deadzone and |dx| > |dy|
        │                                         │
  vertical intent:                            horizontal intent:
  down = Show Desktop toggle                  open the switcher by
  up = no-op; consume the                     injecting Alt (or Meta)
  rest of the gesture                         press + Tab tap (the
                                              normal Alt+Tab path)
                                                 │
                                          Grid Mode: independent X/Y
                                          accumulators; each crossed
                                          step threshold injects one
                                          arrow key; all swallowed
                                                 │
                                       ┌─────────┴─────────┐
                                 fingers lifted      gesture cancelled
                                       │                 │
                             release synthetic   inject Escape (abort,
                             modifier → TabBox   no activation) + release
                             accept() commits    modifier
                             highlighted window
```

Implementation notes (verified against KWin 6.8):

- The `InputEventFilter` constructor does **not** auto-install; the plugin
  calls `KWin::input()->installInputEventFilter()` explicitly.
- The switcher opens through KWin's normal input pipeline (synthetic
  modifier + Tab tap), so the TabBox grabs input exactly like a physical
  Alt+Tab. Lifting the fingers releases the synthetic modifier, which makes
  `TabBox::modifiersReleased()` accept the highlighted window — the same
  commit mechanism real Alt+Tab uses.
- Vertical 3-finger gestures are **consumed**, not replayed: KWin 6.8.4-2.1
  does not export `GlobalShortcutsManager::processSwipe*` from libkwin
  (lazy symbol lookup aborts the compositor on first call), and passing
  them through natively reaches effect paths that crash some builds.
  Mapped actions instead: down = Show Desktop toggle (direct workspace
  toggle), up = no action.
- **Focus discipline:** KWin's TabBox activates the highlighted window at
  open time (~150 ms). The plugin remembers the pre-switcher active window
  and re-activates it with staggered retries (0–400 ms) so focus stays put
  until the lift; commit/abort cancels pending restores (otherwise a fast
  lift would be undone by a late retry). Activating *ephemeral* window
  types (applet popups, OSDs, menus) during the grab is refused — that
  race once core-dumped KWin.
- **Minimized windows:** KWin's open-time activation un-minimizes the
  highlighted window mid-gesture. A `minimizedChanged` guard re-minimizes
  any window un-minimized while the gesture is open; the commit is exempt
  (committing to a minimized window must restore it).
- Behavior concepts (trigger deadzone, wrong-direction rejection,
  higher-finger-count session lockdown, independent per-axis stepping with
  resets, non-wrapping edges) are ported conceptually from
  [`lwouis/alt-tab-macos`](https://github.com/lwouis/alt-tab-macos). None of
  the macOS input/UI/OS plumbing is used.

### Blur hook (plugin/visuals.cpp)

KWin's blur effect normally only hooks *client* surfaces. KWin-internal
windows can still request blur through a dynamic property: the blur effect
reads `"kwin_blur"` (region) from the window, and KWin's in-process
`KWindowEffects::enableBlurBehind()` sets exactly that property with the
type matching the running KWin build. The plugin's `Visuals` singleton
exposes `setBlurBehind(window, enabled, cornerRadius)` to the theme QML,
which calls it on show/resize with a **rasterized rounded region** matching
the card's corner radius (run-length extracted from an antialiased
rounded-rect mask), so the blur follows the rounded card exactly.

### Switcher layout (tabbox/)

A standard KWin Window Switcher KPackage (`metadata.json` +
`contents/ui/main.qml`), selected via `[TabBox] LayoutName=win11_grid` in
kwinrc. It renders, in the stock `thumbnail_grid` arrangement:

- bare rounded **thumbnails** (live `KWin.WindowThumbnail`) — no container
  boxes around previews,
- the **app icon overlapping the bottom-center edge** of each thumbnail,
- the **window title centre-justified below** the thumbnail,
- an accent-colored selection **ring hugging the thumbnail** (plus a stock-
  style tinted cell fill when selected),
- a responsive near-square grid (single strip for a few windows, up to 6
  columns), non-wrapping edges, Left/Right/Up/Down + Enter/click.

The backdrop card is a rounded acrylic-style panel: neutral tint whose
opacity follows `card_alpha`, top-light sheen and edge light whose strength
follows `card_style`, and the real backdrop blur from the hook above.

### Live settings (plugin/visuals.cpp + app/)

`Visuals` is a C++ singleton registered as the QML type `Visuals`
(`org.kde.win11swipe` 1.0). It watches `~/.config/win11swipe/config.ini`
and emits notify signals on change, so card opacity/style updates reach the
open switcher on the next swipe — no restarts. (Theme *QML* edits still
need a logout/login: KWin caches the switcher component per session.)

The settings app (`app/settings.cpp`, installed to `~/.local/bin` and as a
menu entry named "Three fingy gesture Windows 10/11") prefills every knob
from the ini, saves line-preserving (comments survive), and closes itself.

## Install

```sh
./scripts/install.sh          # build + install (asks for sudo once)
```

Then **restart KWin** (log out / log back in) so the plugin loads. Verify:

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadedPlugins
# should list "win11swipe"
```

Uninstall: `./scripts/uninstall.sh` (removes everything, restores the
previous switcher layout).

### pacman hook

`install.sh` installs `/etc/pacman.d/hooks/win11swipe-rebuild.hook` +
`/usr/local/bin/win11swipe-rebuild`: after every `kwin` package upgrade the
plugin is rebuilt automatically (KWin bakes its version into the plugin IID
and refuses mismatching plugins). Skip with
`./scripts/install.sh --no-hook`.

## Configuration

`~/.config/win11swipe/config.ini` (created on first KWin start, reloaded
live when edited — the settings app is the friendly UI for it):

| Key | Default | Meaning |
|-----|---------|---------|
| `deadzone` | 30 | Horizontal travel before a 3-finger swipe counts as "horizontal intent" and opens the switcher |
| `wrong_direction_max` | 70 | Vertical travel that rejects horizontal intent |
| `step_x` / `step_y` | 90 | Finger travel per grid step (horizontal / vertical) |
| `sensitivity` | 1.0 | Scales touchpad deltas before accumulation (0.1–8) |
| `card_alpha` | 1 | Card opacity 0.1–1.0 (live) |
| `card_style` | `blur` | `blur` = acrylic sheen/edge strength; `transparent` = clean see-through (live) |
| `transparent_card` | true | Legacy key, only used when `card_style` is absent |

All distances are in touchpad gesture units — the same scale KWin uses for
its built-in virtual-desktop swipe (a full desktop switch takes 200 units).

Disable the plugin without uninstalling:

```sh
kwriteconfig6 --file kwinrc --group Plugins --key win11swipeEnabled --value false
# then restart KWin
```

## Portability

- **Runtime:** any KDE **Plasma 6** system (the theme imports Kirigami and
  Plasma components, so bare KWin without Plasma is not enough). Qt6 +
  KF6 (KWindowSystem, KConfig) come with Plasma.
- **KWin ABI:** the plugin is compiled against your KWin headers and KWin
  refuses plugins with a mismatching IID — on another distro or after a
  KWin upgrade, rebuild against that KWin (the pacman hook automates this
  on Arch; elsewhere: plain `cmake` build + install the `.so`).
- **Display server:** developed and tested on Wayland; X11 is not
  guaranteed.
- Touchpad swipe gestures come from libinput via KWin's input stack —
  standard on any Linux desktop.

## Testing

See **docs/TESTING.md** for the step-by-step plan (nested-session smoke
test, live-session gesture tests, the `scripts/test-swipe.py`
deterministic injector, troubleshooting).

> **Note:** always start nested `kwin_wayland` test sessions with
> `--no-global-shortcuts` — a nested KWin otherwise registers duplicate
> shortcut actions against the live session's embedded kglobalaccel engine
> and can break your live Alt+Tab.

## Known limitations / accepted behaviours

- The switcher only opens if your "Walk Through Windows" shortcut is a
  Tab-based binding (KDE defaults Alt+Tab / Meta+Tab work; the plugin
  auto-detects Alt vs Meta from `kglobalshortcutsrc`).
- From the **Show Desktop view**, triggering the switcher restores/shows
  windows (KWin's open-time activation un-hides the highlighted window);
  accepted behaviour, not fought.
- **Keyboard** Alt+Tab still un-minimizes/raises the highlighted window at
  open: that is stock KWin TabBox behaviour; the plugin never sees keyboard
  events, so it cannot intercept it.
- The grid does not wrap at edges (deliberate — matches Windows and
  `alt-tab-macos`'s `allowWrap: false`).
- KWin scripts registering their own *3-finger* swipe gestures will not see
  horizontal 3-finger swipes anymore (that's the point of the hijack);
  4-finger and 1–2 finger gestures are unaffected.
- Vertical 3-finger swipes are consumed by win11swipe (down = Show Desktop,
  up = no-op). Vertical desktop switching remains available via keyboard
  shortcuts.

## Credits

- Behavior & feel reference: [lwouis/alt-tab-macos](https://github.com/lwouis/alt-tab-macos)
  (conceptual port only).
- Layout reference: KWin's stock `thumbnail_grid` switcher
  (`/usr/share/kwin/tabbox/thumbnail_grid/`).

# Testing win11swipe

Step-by-step test plan, from safe smoke tests to live gesture testing.

> **Gesture delivery note:** touchpad swipe gestures are consumed by the
> *live* KWin (its `GlobalShortcutFilter` swipes all ≥3-finger gestures
> before they can be forwarded), so **nested sessions never receive 3-finger
> gestures from your touchpad**. Nested sessions can only prove "the plugin
> loads"; use them with `--no-global-shortcuts` (see section 2) and do all
> switcher/gesture testing in the **live** session (physically, or with the
> deterministic `scripts/test-swipe.py` injector, which creates a virtual
> touchpad that the live KWin reads).

---

## 0. Prerequisites

```sh
cd ~/Downloads/three-fingy
./scripts/install.sh            # builds + installs; asks for sudo once
```

The installer:
1. builds `build/win11swipe.so`,
2. installs it to `/usr/lib/qt6/plugins/kwin/plugins/`,
3. installs the QML package to `~/.local/share/kwin/tabbox/win11_grid/`,
4. sets `[TabBox] LayoutName=win11_grid` in `kwinrc` (previous value saved
   for the uninstaller),
5. installs the pacman rebuild hook (skip with `--no-hook`).

---

## 1. Static checks (no session restart needed)

### QML syntax & rendering

```sh
/usr/lib/qt6/bin/qmllint tabbox/contents/ui/main.qml        # expect no errors
/usr/lib/kwin-tabbox-preview tabbox/contents/ui/main.qml    # interactive preview
```

`kwin-tabbox-preview` opens a window with example windows rendered in your
grid: check the layout, the selection ring, and press the **arrow keys**
(non-wrapping 2D navigation), **Enter** (activate), **Esc** (quit).

### Plugin binary sanity

```sh
cmake --build build            # must compile with zero errors/warnings of note
strings build/win11swipe.so | grep PluginFactoryInterface
# → org.kde.kwin.PluginFactoryInterface6.8.4  (must match your kwin version)
```

---

## 2. Nested-session smoke test (safe — your live desktop is untouched)

> **⚠️ KGlobalAccel collision — read before starting a nested session.**
> A nested `kwin_wayland` shares your session bus. Plasma 6.8's KWin embeds
> the kglobalaccel engine *and* owns the `org.kde.kglobalaccel` D-Bus service,
> so a nested KWin cannot register that service and instead talks to the
> **live** KWin's engine, registering duplicate shortcut actions ("Walk
> Through Windows", …). That duplicate registration can **clear the live
> session's shortcut assignments** — observed in the wild: live Alt+Tab
> stopped working while a nested session ran.
>
> **Always start nested sessions with `--no-global-shortcuts`.** In that
> mode the nested session does not touch kglobalaccel at all. Consequence:
> keyboard Alt+Tab (and every other global shortcut) does **not** work
> inside the nested session — so nested sessions can only smoke-test
> "the plugin loads and KWin doesn't crash". All shortcut/switcher/gesture
> testing happens in the **live** session (section 3).
>
> If live Alt+Tab ever dies after running a nested session *without* the
> flag: re-assign it in System Settings → Keyboard → Shortcuts → "Walk
> Through Windows", or simply log out and back in.

Start a nested KWin session (runs inside a window on your live desktop;
**Right Ctrl** grabs the pointer/keyboard into it, Right Ctrl again frees
them):

```sh
QT_LOGGING_RULES="win11swipe.*=true" \
  kwin_wayland --wayland-display "$WAYLAND_DISPLAY" --socket win11test \
  --width 1280 --height 800 --no-global-shortcuts
```

Check the terminal where you started it:

```
win11swipe.plugin: loaded — 3-finger horizontal swipe opens the Windows-style window switcher (config: /home/<you>/.config/win11swipe/config.ini)
```

If that line appears (and no KWin crash follows), the plugin loads cleanly
inside KWin. That is all a nested session can prove here — close it when
done (Ctrl+C in its terminal or close its window).

> **Note on QML edits:** the running KWin caches parsed switcher QML in its
> engine for the whole session (the cache survives switcher hide/show
> cycles). After editing `tabbox/contents/ui/main.qml` and re-installing the
> package, **restart KWin** (log out / log back in) for the change to take
> effect.

---

## 3. Live-session gesture tests

Load the plugin into your live KWin: **log out and log back in** (KWin
loads plugins only at startup, and also caches switcher QML per session —
see section 2). Verify:

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadedPlugins
# → ["win11swipe", ...]
```

Open 3+ windows on your current desktop, then run through this matrix.
Each row lists what **must** happen.

| # | Action | Expected result |
|---|--------|-----------------|
| 1 | Quick 3-finger swipe left or right | `win11_grid` switcher opens, next window highlighted |
| 2 | Keep fingers down, swipe right/left in steps | Selection moves right/left one tile per `step_x`; **no** desktop switch; cursor doesn't move |
| 3 | Keep fingers down, swipe up/down | Selection moves up/down rows (non-wrapping at edges) |
| 4 | Keep fingers down, swipe diagonally | Selection moves diagonally (both axes step) |
| 5 | Lift all fingers | Highlighted window is focused, switcher closes |
| 6 | Slow 3-finger swipe, mostly vertical | No switcher; native 3-finger vertical gesture works (desktop up/down if your desktop grid has >1 row, otherwise nothing visible) |
| 7 | 4-finger horizontal swipe | Native desktop switch (left/right); **no** switcher |
| 8 | 3-finger swipe, then add a 4th finger mid-swipe | Switcher aborts, no window switch |
| 9 | 4-finger swipe, lift one finger to continue with 3, keep swiping horizontally | Switcher does **not** open (finger-count lockdown); lifting all fingers ends cleanly |
| 10 | 3-finger tap without movement | Nothing happens |

After the matrix, tune to taste in `~/.config/win11swipe/config.ini`
(changes apply immediately — the plugin watches the file):

- switcher opens too eagerly/late → adjust `deadzone`
- vertical swipes occasionally open the switcher → raise
  `wrong_direction_max` (or lower `deadzone`)
- navigation too fast/slow → adjust `step_x` / `step_y`

### Deterministic gesture injection (experimental)

`scripts/test-swipe.py` creates a **virtual touchpad** via `/dev/uinput`
(libinput accepts it: classification and sanity checks verified), but its
gesture *delta scaling* is unconfirmed — libinput normalizes gesture deltas
by the pad's assumed physical size, so full-range synthetic swipes may not
cross the configured thresholds. Treat it as best-effort; **physical
touchpad swipes are the reliable test vehicle**.

```sh
python3 scripts/test-swipe.py                     # 3-finger horizontal (row 1-5)
python3 scripts/test-swipe.py vertical            # row 6
python3 scripts/test-swipe.py four                # row 7
python3 scripts/test-swipe.py cancel              # row 8
python3 scripts/test-swipe.py lockdown            # row 9
python3 scripts/test-swipe.py tap                 # row 10
python3 scripts/test-swipe.py diagonal --pause 2  # rows 2-4 with a 2s hold
```

Notes:
- The virtual device is visible to the live KWin (that's what makes it
  work); remove it is automatic when the script exits.
- Distances are in virtual touchpad units (1920×1080 space). If a gesture
  doesn't fire, raise `--distance` (e.g. `--distance 700`) or lower the
  config thresholds.
- To watch what libinput actually delivers, run
  `sudo libinput debug-events | grep -i "swipe\|touchpad"` in another
  terminal while the script runs.
- The script needs write access to `/dev/uinput` (your user already has an
  ACL for it; otherwise prepend `sudo`).

---

## 4. Troubleshooting

**KWin/Plasma crashed on a vertical swipe — historical root causes (kept
for the record):**
1. *Symbol lookup error (win11swipe's bug, fixed):* KWin 6.8.4-2.1 does
   not export `GlobalShortcutsManager::processSwipeStart/Update/End/Cancel`
   from libkwin (headers declare them, library hides them). win11swipe's
   vertical "replay" path called them; lazy PLT binding resolved on first
   call → the compositor aborted mid-swipe. Journal signature:
   `symbol lookup error: .../win11swipe.so: undefined symbol:
   _ZN4KWin22GlobalShortcutsManager17processSwipeStartENS_10DeviceTypeEj`.
   Fixed by removing the replay path: vertical 3-finger swipes are now
   swallowed by the plugin.
2. *Overview effect SIGSEGV (upstream):* vertical swipes with palm contact
   register as 4 contacts and partially activate Overview
   (`EffectTogglableState::partialActivate → QuickSceneEffect::addScreen →
   QQmlComponent::create → SIGSEGV`). Mitigated by disabling the Overview
   effect (`[Plugins] overviewEnabled=false`, already set in your kwinrc).
- Repro/capture tooling: `scripts/capture-crash.sh` — run it, reproduce,
  then analyze `/tmp/win11swipe-crash-capture.log` (diffs coredumps,
  process lifetimes and journal around the repro).

**Switcher shows "No open windows" although windows are open?**
- Fixed version of `win11_grid` reads the window count from the GridView.
  If you still see the placeholder, the running KWin is using a *cached*
  copy of the old QML — log out / log back in (section 2 note).

**Alt+Tab (or any global shortcut) stopped working in the live session?**
- Almost certainly a nested KWin session ran *without* `--no-global-shortcuts`
  and its duplicate kglobalaccel registrations cleared the live session's
  shortcut assignments (see the warning in section 2).
- Fix: System Settings → Keyboard → Shortcuts → re-assign "Walk Through
  Windows" (Alt+Tab), or log out / log back in (rebuilds the assignment
  table from `~/.config/kglobalshortcutsrc`).
- Prevention: never run a nested session without `--no-global-shortcuts`.

**Plugin not in `LoadedPlugins`?**
- Did you log out/in after installing? Plugins load only at KWin startup.
- Version mismatch after a `kwin` upgrade? The pacman hook rebuilds
  automatically; rebuild manually with `sudo /usr/local/bin/win11swipe-rebuild`
  and log out/in. Check: `strings /usr/lib/qt6/plugins/kwin/plugins/win11swipe.so | grep PluginFactoryInterface`
  must show your current kwin version.
- Disabled in kwinrc? `kreadconfig6 --file kwinrc --group Plugins --key win11swipeEnabled`
  must not be `false`.

**Switcher doesn't appear on swipe, but Alt+Tab (keyboard) works?**
- The gesture didn't reach the plugin: check KWin logs
  (`journalctl --user -t kwin_wayland | tail`, or
  `QT_LOGGING_RULES="win11swipe.*=true"` in a nested session).
- Your "Walk Through Windows" shortcut may be rebound to something without
  Tab (defaults Alt+Tab/Meta+Tab work — the plugin auto-detects Alt vs Meta).

**Switcher appears but navigation does nothing?**
- The QML package must be the selected layout:
  `kreadconfig6 --file kwinrc --group TabBox --key LayoutName` → `win11_grid`.
- Check `~/.local/share/kwin/tabbox/win11_grid/contents/ui/main.qml` exists.
- KWin warns about broken switchers via a notification; also check
  `journalctl` for `kwin tabbox` warnings.

**Desktop switches happen during a horizontal 3-finger swipe?**
- The gesture never reached the plugin (see above), or the swipe was too
  vertical and was (correctly) handed to the native gesture — tune
  `wrong_direction_max` / `deadzone`.

**Stuck modifier / switcher won't close?**
- The plugin releases its synthetic keys on every end/cancel path; if you
  ever see a stuck state, press and release Alt once physically. Restarting
  KWin (log out/in) always clears it.

**Uninstall everything:**

```sh
./scripts/uninstall.sh
```

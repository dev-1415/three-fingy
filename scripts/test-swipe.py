#!/usr/bin/env python3
"""
test-swipe.py — EXPERIMENTAL synthetic touchpad swipe injector for
testing win11swipe.

Creates a virtual touchpad through /dev/uinput (protocol B multitouch + the
BTN_TOOL_* buttons libinput uses to classify a device as a touchpad — the
device is accepted by libinput: classification and sanity checks verified),
then drives N fingers across the surface so libinput — and therefore KWin —
sees a genuine swipe gesture.

CAVEAT: libinput normalizes gesture deltas by the pad's assumed physical
size, so this virtual pad's delta scaling is unconfirmed — full-range
synthetic swipes may not cross the configured thresholds. Use it as a
best-effort aid; physical touchpad swipes are the reliable test vehicle.

The virtual device is visible to *every* input consumer: on a live session
the real KWin reacts to it (that is the point), and in a nested test
session both compositors will react simultaneously.

Requirements:
  * read/write access to /dev/uinput (root, or the file ACL / input group)
  * no Python packages beyond the standard library

Usage examples:
  ./test-swipe.py                     # 3-finger horizontal swipe (default)
  ./test-swipe.py horizontal --direction left
  ./test-swipe.py vertical            # must stay native (no switcher)
  ./test-swipe.py diagonal            # 2D grid navigation
  ./test-swipe.py four                # 4 fingers: native desktop switch
  ./test-swipe.py cancel              # interrupt mid-gesture: switcher aborts
  ./test-swipe.py lockdown            # 4 fingers -> lift to 3: no trigger
  ./test-swipe.py tap                 # 3-finger touch without movement

Distances are in virtual touchpad coordinates (X: 0-1920, Y: 0-1080).
If a gesture does not fire, increase --distance, or tune the thresholds in
~/.config/win11swipe/config.ini. Watch what libinput actually sees with:
  sudo libinput debug-events --show-key-strokes | grep -i swipe
"""

import argparse
import fcntl
import os
import struct
import sys
import time

# ---------------------------------------------------------------------------
# evdev / uinput constants (from <linux/input-event-codes.h>, <linux/uinput.h>)
# ---------------------------------------------------------------------------
EV_SYN = 0x00
EV_KEY = 0x01
EV_ABS = 0x03
SYN_REPORT = 0

BUS_USB = 0x03

BTN_TOOL_FINGER = 0x145
BTN_TOOL_QUINTTAP = 0x148
BTN_TOUCH = 0x14A
BTN_TOOL_DOUBLETAP = 0x14D
BTN_TOOL_TRIPLETAP = 0x14E
BTN_TOOL_QUADTAP = 0x14F
TOOL_BUTTONS = [BTN_TOOL_FINGER, BTN_TOOL_DOUBLETAP, BTN_TOOL_TRIPLETAP,
                BTN_TOOL_QUADTAP, BTN_TOOL_QUINTTAP]

ABS_X = 0x00
ABS_Y = 0x01
ABS_MT_SLOT = 0x2F
ABS_MT_TOUCH_MAJOR = 0x30
ABS_MT_POSITION_X = 0x35
ABS_MT_POSITION_Y = 0x36
ABS_MT_TRACKING_ID = 0x39

# ioctl numbers, computed the same way the kernel's _IO/_IOW macros do.
_IOC_NRBITS = 8
_IOC_TYPEBITS = 8
_IOC_SIZEBITS = 14
_IOC_NRSHIFT = 0
_IOC_TYPESHIFT = _IOC_NRSHIFT + _IOC_NRBITS
_IOC_SIZESHIFT = _IOC_TYPESHIFT + _IOC_TYPEBITS
_IOC_DIRSHIFT = _IOC_SIZESHIFT + _IOC_SIZEBITS
_IOC_NONE = 0
_IOC_WRITE = 1
_IOC_READ = 2


def _ioc(direction, typ, nr, size):
    return (direction << _IOC_DIRSHIFT) | (ord(typ) << _IOC_TYPESHIFT) | \
           (nr << _IOC_NRSHIFT) | (size << _IOC_SIZESHIFT)


UI_DEV_CREATE = _ioc(_IOC_NONE, 'U', 1, 0)
UI_DEV_DESTROY = _ioc(_IOC_NONE, 'U', 2, 0)
UI_DEV_SETUP = _ioc(_IOC_WRITE, 'U', 3, 92)      # struct uinput_setup
UI_ABS_SETUP = _ioc(_IOC_WRITE, 'U', 4, 28)      # struct uinput_abs_setup
UI_SET_EVBIT = _ioc(_IOC_WRITE, 'U', 100, 4)
UI_SET_KEYBIT = _ioc(_IOC_WRITE, 'U', 101, 4)
UI_SET_ABSBIT = _ioc(_IOC_WRITE, 'U', 103, 4)

# struct input_event: timeval(2 x 64-bit) + u16 type + u16 code + s32 value
# NOTE: use 'q' (guaranteed 8 bytes) — in standard-mode struct 'l' is only 4.
EVENT_FORMAT = '<qqHHi'
EVENT_SIZE = struct.calcsize(EVENT_FORMAT)

# Virtual touchpad coordinate space (roughly "screen pixels").
SPACE_W = 1920
SPACE_H = 1080


class VirtualTouchpad:
    """A libinput-recognised virtual touchpad driven through /dev/uinput."""

    def __init__(self, name='win11swipe-test-touchpad'):
        self.fd = None
        self.name = name
        self._next_tracking_id = 1
        self._slots = {}        # slot -> (x, y, tracking_id)
        self._tool_count = 0    # currently pressed tool-button level

    # -- device lifecycle ---------------------------------------------------
    def open(self):
        try:
            self.fd = os.open('/dev/uinput', os.O_WRONLY | os.O_NONBLOCK)
        except OSError as exc:
            raise SystemExit(
                f'cannot open /dev/uinput: {exc}\n'
                'Hint: run with sudo, or add a udev rule/ACL for /dev/uinput.')

        for evbit in (EV_SYN, EV_KEY, EV_ABS):
            fcntl.ioctl(self.fd, UI_SET_EVBIT, evbit)
        for button in [BTN_TOUCH] + TOOL_BUTTONS:
            fcntl.ioctl(self.fd, UI_SET_KEYBIT, button)
        for axis in (ABS_X, ABS_Y, ABS_MT_SLOT, ABS_MT_TOUCH_MAJOR,
                     ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID):
            fcntl.ioctl(self.fd, UI_SET_ABSBIT, axis)

        # Axis ranges: X/Y in a 1920x1080 "pixel" space, slots/ids unbounded.
        # NOTE: libinput's touchpad sanity check (tp_pass_sanity_check)
        # requires the device to declare ABS_X, ABS_Y and BTN_TOUCH in
        # addition to the multitouch slots — without them libinput refuses
        # the device ("device failed touchpad sanity checks").
        ranges = {
            ABS_X: (0, SPACE_W),
            ABS_Y: (0, SPACE_H),
            ABS_MT_SLOT: (0, 9),
            ABS_MT_TOUCH_MAJOR: (0, 255),
            ABS_MT_POSITION_X: (0, SPACE_W),
            ABS_MT_POSITION_Y: (0, SPACE_H),
            ABS_MT_TRACKING_ID: (0, 65535),
        }
        for code, (minimum, maximum) in ranges.items():
            # struct uinput_abs_setup: u16 code, u16 filler, input_absinfo
            payload = struct.pack('<HH', code, 0) + \
                struct.pack('<iiiiii', 0, minimum, maximum, 0, 0, 0)
            fcntl.ioctl(self.fd, UI_ABS_SETUP, payload)

        # struct uinput_setup: input_id (4 x u16) + name[80] + u32 ff_max
        name_bytes = self.name.encode('utf-8')[:79]
        setup = struct.pack('<HHHH', BUS_USB, 0x1111, 0x2222, 0x0001) + \
            name_bytes.ljust(80, b'\0') + struct.pack('<I', 0)
        fcntl.ioctl(self.fd, UI_DEV_SETUP, setup)
        fcntl.ioctl(self.fd, UI_DEV_CREATE)

    def close(self):
        if self.fd is not None:
            try:
                fcntl.ioctl(self.fd, UI_DEV_DESTROY)
                os.close(self.fd)
            except OSError:
                pass
            self.fd = None

    # -- event emission -----------------------------------------------------
    def _emit(self, ev_type, code, value):
        event = struct.pack(EVENT_FORMAT, 0, 0, ev_type, code, value)
        try:
            os.write(self.fd, event)
        except BlockingIOError:
            time.sleep(0.001)
            os.write(self.fd, event)

    def _syn(self):
        self._emit(EV_SYN, SYN_REPORT, 0)

    def _key(self, code, pressed):
        self._emit(EV_KEY, code, 1 if pressed else 0)

    # -- touch protocol B ---------------------------------------------------
    def _select_slot(self, slot):
        self._emit(EV_ABS, ABS_MT_SLOT, slot)

    def place_finger(self, slot, x, y):
        tracking_id = self._next_tracking_id
        self._next_tracking_id += 1
        self._slots[slot] = (x, y, tracking_id)
        self._select_slot(slot)
        self._emit(EV_ABS, ABS_MT_TRACKING_ID, tracking_id)
        self._emit(EV_ABS, ABS_MT_TOUCH_MAJOR, 15)
        self._emit(EV_ABS, ABS_MT_POSITION_X, int(x))
        self._emit(EV_ABS, ABS_MT_POSITION_Y, int(y))
        self._set_tool_count(len(self._slots))

    def move_finger(self, slot, x, y):
        if slot not in self._slots:
            return
        self._slots[slot] = (x, y, self._slots[slot][2])
        self._select_slot(slot)
        self._emit(EV_ABS, ABS_MT_POSITION_X, int(x))
        self._emit(EV_ABS, ABS_MT_POSITION_Y, int(y))

    def lift_finger(self, slot):
        if slot not in self._slots:
            return
        del self._slots[slot]
        self._select_slot(slot)
        self._emit(EV_ABS, ABS_MT_TRACKING_ID, -1)  # 0xFFFFFFFF in protocol B
        self._set_tool_count(len(self._slots))

    def _set_tool_count(self, count):
        """Press/release the cumulative BTN_TOOL_* buttons for n fingers.

        BTN_TOUCH tracks "any finger down", as real touchpads report it.
        """
        count = max(0, min(count, len(TOOL_BUTTONS)))
        self._key(BTN_TOUCH, count > 0)
        while self._tool_count < count:
            self._key(TOOL_BUTTONS[self._tool_count], True)
            self._tool_count += 1
        while self._tool_count > count:
            self._tool_count -= 1
            self._key(TOOL_BUTTONS[self._tool_count], False)

    def frame(self):
        self._syn()

    def lift_all(self):
        for slot in sorted(self._slots, reverse=True):
            self.lift_finger(slot)
        self.frame()


# ---------------------------------------------------------------------------
# Gesture scenarios
# ---------------------------------------------------------------------------
def place_fingers(pad, count, cx, cy, spacing=70):
    start_x = cx - spacing * (count - 1) / 2
    for i in range(count):
        pad.place_finger(i, start_x + i * spacing, cy)
    pad.frame()


def move_all(pad, count, dx_total, dy_total, steps, delay):
    start = {i: (pad._slots[i][0], pad._slots[i][1]) for i in range(count) if i in pad._slots}
    for step in range(1, steps + 1):
        frac = step / steps
        for i, (x0, y0) in start.items():
            pad.move_finger(i, x0 + dx_total * frac, y0 + dy_total * frac)
        pad.frame()
        time.sleep(delay)


def run_scenario(pad, args):
    cx, cy = SPACE_W // 2, SPACE_H // 2
    fingers = args.fingers

    if args.scenario == 'tap':
        print('tap: 3 fingers touch briefly, no movement, lift — nothing should happen')
        place_fingers(pad, fingers, cx, cy)
        time.sleep(0.2)
        pad.lift_all()
        return

    if args.scenario == 'cancel':
        print('cancel: swipe with 3 fingers, then lift one finger mid-gesture — '
              'the switcher must abort without switching windows')
        place_fingers(pad, fingers, cx, cy)
        time.sleep(0.15)
        move_all(pad, fingers, args.distance * 0.5, 0, args.steps // 2, args.delay)
        time.sleep(args.pause)
        print('  lifting one finger now (gesture should be cancelled) ...')
        pad.lift_finger(fingers - 1)
        pad.frame()
        time.sleep(args.pause + 0.4)
        pad.lift_all()
        return

    if args.scenario == 'lockdown':
        print('lockdown: start with 4 fingers, lift one to continue with 3 — '
              'the 3-finger switcher trigger must stay locked out '
              '(a native 3/4-finger desktop switch may occur instead)')
        place_fingers(pad, 4, cx, cy)
        time.sleep(0.15)
        move_all(pad, 4, args.distance * 0.3, 0, args.steps // 3, args.delay)
        time.sleep(0.3)
        print('  lifting one finger now (4 -> 3 fingers) ...')
        pad.lift_finger(3)
        pad.frame()
        time.sleep(0.2)
        move_all(pad, 3, args.distance * 0.7, 0, args.steps * 2 // 3, args.delay)
        time.sleep(args.pause)
        pad.lift_all()
        return

    # horizontal / vertical / diagonal
    if args.scenario == 'vertical':
        dy = -args.distance if args.direction == 'up' else args.distance
        dx = 0
        description = f'{fingers}-finger vertical swipe ({args.direction}) — ' \
                      'must NOT open the switcher (native gesture wins)'
    elif args.scenario == 'diagonal':
        sign = -1 if args.direction == 'left' else 1
        dx, dy = args.distance * sign, args.distance * 0.9
        description = f'{fingers}-finger diagonal swipe — grid navigation in 2D'
    else:  # horizontal (also used by the "four" scenario)
        sign = -1 if args.direction == 'left' else 1
        dx, dy = args.distance * sign, 0
        description = f'{fingers}-finger horizontal swipe — ' + (
            'opens the Windows-style switcher, lift commits'
            if fingers == 3 else
            'native desktop switch expected')

    print(f'{args.scenario}: {description}')
    place_fingers(pad, fingers, cx, cy)
    time.sleep(0.15)  # let libinput settle before moving
    move_all(pad, fingers, dx, dy, args.steps, args.delay)
    if args.pause > 0:
        print(f'  holding fingers for {args.pause:.1f}s (observe the grid) ...')
        time.sleep(args.pause)
    pad.lift_all()
    print('  fingers lifted — selection should be committed now')


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('scenario', nargs='?', default='horizontal',
                        choices=['horizontal', 'vertical', 'diagonal', 'four',
                                 'cancel', 'lockdown', 'tap'],
                        help='gesture scenario to inject (default: horizontal)')
    parser.add_argument('--fingers', type=int, default=None,
                        help='finger count (default: 3, or 4 for the "four" scenario)')
    parser.add_argument('--direction', default=None,
                        help='right/left (horizontal, diagonal) or up/down (vertical)')
    parser.add_argument('--distance', type=int, default=500,
                        help=f'total travel in virtual touchpad units (default: 500, '
                             f'space is {SPACE_W}x{SPACE_H})')
    parser.add_argument('--steps', type=int, default=40,
                        help='movement updates per swipe (default: 40)')
    parser.add_argument('--delay', type=float, default=0.012,
                        help='seconds between movement updates (default: 0.012)')
    parser.add_argument('--pause', type=float, default=0.8,
                        help='seconds to hold fingers after moving, before lifting '
                             '(default: 0.8)')
    args = parser.parse_args()

    if args.scenario == 'four' and args.fingers is None:
        args.fingers = 4
    if args.fingers is None:
        args.fingers = 3
    if args.direction is None:
        args.direction = 'default'
    if not (1 <= args.fingers <= 5):
        parser.error('--fingers must be between 1 and 5')

    pad = VirtualTouchpad()
    try:
        pad.open()
    except SystemExit:
        raise
    print(f'created virtual touchpad "{pad.name}" '
          f'(/dev/uinput, {SPACE_W}x{SPACE_H} coordinate space)')
    try:
        run_scenario(pad, args)
        time.sleep(0.3)
    finally:
        pad.close()
        print('virtual touchpad removed')


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(130)

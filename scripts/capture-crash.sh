#!/bin/bash
# Win11swipe crash capture — run this, then reproduce the vertical-swipe
# crash while it watches. It records baselines, detects a NEW core dump or a
# kwin/plasmashell restart, dumps the backtrace + journal, and writes
# everything to /tmp/win11swipe-crash-capture.log for analysis.
out=/tmp/win11swipe-crash-capture.log
: > "$out"

{
    echo "=== baseline $(date) ==="
    coredumpctl list --no-pager | tail -3
    echo "--- processes:"
    ps -o pid,lstart,cmd -C kwin_wayland,plasmashell 2>/dev/null
    echo "--- journal (2 min before repro):"
    journalctl --since "2 min ago" --no-pager | grep -viE "swapchain|UFW" | tail -30
} >> "$out" 2>&1

echo ">>> REPRODUCE NOW: swipe vertically with 3 fingers until it crashes."
echo ">>> Watching for up to 120 seconds..."

base_core=$(coredumpctl list --no-pager | tail -1)
base_pids=$(ps -C kwin_wayland -o pid= | tr -d ' ')
base_shell=$(ps -C plasmashell -o pid= | tr -d ' ')

changed=0
for i in $(seq 1 120); do
    sleep 1
    now_core=$(coredumpctl list --no-pager | tail -1)
    now_pids=$(ps -C kwin_wayland -o pid= | tr -d ' ')
    now_shell=$(ps -C plasmashell -o pid= | tr -d ' ')
    if [ "$now_core" != "$base_core" ] || [ "$now_pids" != "$base_pids" ] || [ "$now_shell" != "$base_shell" ]; then
        changed=1
        {
            echo "=== CHANGE DETECTED after ${i}s ==="
            echo "--- coredumpctl:"
            coredumpctl list --no-pager | tail -3
            pid=$(echo "$now_core" | awk '{print $4}')
            if [ -n "$pid" ] && [ "$pid" != "0" ]; then
                echo "--- backtrace of PID $pid:"
                coredumpctl info "$pid" --no-pager | tail -60
            fi
        } >> "$out" 2>&1
        break
    fi
done

{
    echo "=== changed=$changed (1 = core/process death detected, 0 = nothing died) ==="
    echo "--- journal during/after repro:"
    journalctl --since "130 sec ago" --no-pager | grep -viE "swapchain|UFW" | tail -60
    echo "--- processes now:"
    ps -o pid,lstart,cmd -C kwin_wayland,plasmashell 2>/dev/null
} >> "$out" 2>&1

echo "Done. Log written to $out"

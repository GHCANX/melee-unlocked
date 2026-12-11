#!/bin/bash
# The launcher (in front, in Xephyr) takes the adapter; a process named melee_source starts: the launcher must let go
# within about half a second, the probe (standing in for the game) must open it; the stand-in ends: the launcher takes it back.
S=/tmp/claude-1000/s/861120913820/scratchpad; H=$S/handoff
held() { ls -l /proc/$LP/fd 2>/dev/null | grep -c bus/usb; }
Xephyr :7 -screen 1400x800 -ac -nolisten tcp >/dev/null 2>&1 & XP=$!; sleep 1.5
cd "$H/Melee Unlocked"
DISPLAY=:7 WAYLAND_DISPLAY= QT_QPA_PLATFORM=xcb MELEE_LAUNCHER_TEST=1 MELEE_YOUGAME_SITE=http://127.0.0.1:9 MELEE_LAUNCHER_TEST_NO_API=1 \
  MELEE_UPDATER_TEST_BASE=http://127.0.0.1:9 XDG_DATA_HOME=$H/data XDG_CONFIG_HOME=$H/config ./MeleeUnlocked > $H/launcher.log 2>&1 & LP=$!
sleep 3; DISPLAY=:7 $H/xfocus "Melee Unlocked Launcher"
for i in $(seq 50); do [ "$(held)" -gt 0 ] && break; sleep 0.2; done
echo "1. launcher in front: holds adapter = $(held)"
cp /usr/bin/sleep $H/melee_source; $H/melee_source 30 & GP=$!; T0=$(date +%s.%N)
for i in $(seq 50); do [ "$(held)" -eq 0 ] && break; sleep 0.05; done
echo "2. stand-in game started: launcher holds = $(held) after $(echo "$(date +%s.%N) - $T0" | bc | cut -c1-4) s"
echo "3. the game side opens the adapter:"; $S/lo-qt/out/pad_probe 1 2>&1 | tail -1
kill $GP; wait $GP 2>/dev/null; T0=$(date +%s.%N)
for i in $(seq 60); do [ "$(held)" -gt 0 ] && break; sleep 0.05; done
echo "4. stand-in game ended: launcher holds = $(held) after $(echo "$(date +%s.%N) - $T0" | bc | cut -c1-4) s"
kill $LP; wait $LP 2>/dev/null; kill $XP
grep -v curl-perform $H/launcher.log | tail -5

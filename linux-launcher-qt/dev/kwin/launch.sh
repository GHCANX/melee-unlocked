#!/bin/sh
# Inside KWin: the launcher's --screenshot-pages on platform $1, output to /k/out/$2.
plat=$1; tag=$2; out=/k/out/$tag; rm -rf $out; mkdir -p $out "/tmp/mu/Melee Unlocked"
cp /b/MeleeUnlocked "/tmp/mu/Melee Unlocked/"; printf 'lobbypreview=1\nkept-unknown=1\n' > "/tmp/mu/Melee Unlocked/launcher.ini"
cd "/tmp/mu/Melee Unlocked"
{ echo "platform=$plat WAYLAND_DISPLAY=$WAYLAND_DISPLAY DISPLAY=$DISPLAY"
  [ "$plat" = xcb ] && (sleep 4; xdotool search --name 'Melee' 2>/dev/null | while read w; do echo "x11 window $w: $(xdotool getwindowname $w) geometry $(xdotool getwindowgeometry $w | tail -2 | tr '\n' ' ')"; xprop -id $w _NET_WM_STATE _KDE_NET_WM_FRAME_STRUT _NET_FRAME_EXTENTS 2>&1; done) &
  QT_QPA_PLATFORM=$plat HOME=/tmp/h XDG_DATA_HOME=/tmp/h/d MELEE_LAUNCHER_TEST=1 MELEE_LAUNCHER_TEST_NO_API=1 \
    MELEE_YOUGAME_SITE=http://127.0.0.1:9 MELEE_UPDATER_TEST_BASE=http://127.0.0.1:9 \
    timeout 90 ./MeleeUnlocked --screenshot-pages $out 2>&1 | grep -v 'curl-perform' | tail -8
  echo "launcher exit $?"; grep -c kept-unknown launcher.ini; } > $out/run.log 2>&1

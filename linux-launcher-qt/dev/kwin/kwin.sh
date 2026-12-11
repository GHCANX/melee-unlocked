#!/bin/sh
# KWin 5.27 headless (virtual output) with Xwayland; runs "$@" inside it. KWin_W/H/SCALE pick the screen.
cp /usr/bin/kwin_wayland /usr/local/bin/kwin_wayland   # same name, without the file capability Docker won't grant
printf "#!/bin/sh\nexec /usr/bin/Xwayland -shm "\$@"\n" > /usr/local/bin/Xwayland; chmod +x /usr/local/bin/Xwayland   # no glamor: its GBM path crashes on the virtual output
export XDG_RUNTIME_DIR=/tmp/rt; mkdir -p -m 700 $XDG_RUNTIME_DIR; mkdir -p -m 1777 /tmp/.X11-unix
export KDE_FULL_SESSION=true XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland
exec dbus-run-session -- /usr/local/bin/kwin_wayland --virtual --width ${KWIN_W:-1600} --height ${KWIN_H:-900} \
  --scale ${KWIN_SCALE:-1} --socket wl-k --xwayland --exit-with-session "$*"

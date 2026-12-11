#!/bin/sh
# The Linux launcher's YouGame sign-in by code, its lobby lists, the party and the game's lobby view, against this
# folder's fake_site.py (never the real service). Needs a launcher-only build with lobby_probe
# (linux-launcher-qt/dev/launcher-only). Usage: test_linux_lobby.sh <build out dir> [melee disc for the party step]
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
OUT=$1
ISO=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'kill "$FAKE" 2>/dev/null || true; rm -r "$WORK"' EXIT
mkdir -p "$WORK/home" "$WORK/game"
python3 -I "$HERE/fake_site.py" --port 0 --log "$WORK/fake.jsonl" --portfile "$WORK/port" &
FAKE=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -s "$WORK/port" ] && break; sleep 0.3; done
export HOME="$WORK/home" XDG_DATA_HOME= XDG_CONFIG_HOME= MELEE_LAUNCHER_TEST=1 MELEE_LAUNCHER_TEST_SCRIPT=1 \
       MELEE_LAUNCHER_TEST_NO_API=1 MELEE_YOUGAME_SITE="http://127.0.0.1:$(cat "$WORK/port")"
cd "$WORK"
"$OUT/lobby_probe" "$WORK/game" signin lists view > first.txt 2>&1 || { cat first.txt; exit 1; }
grep -q "signed_in=1" first.txt
grep -q "^player: Kirbo (kirbo) friend=1" first.txt
grep -q "^room: FAKEROOM1" first.txt
grep -q '"friends":\[{' first.txt
[ -f "$WORK/home/.local/share/Melee Unlocked/yougame-signin-other.bin" ]
"$OUT/lobby_probe" "$WORK/game" restore signout > second.txt 2>&1 || { cat second.txt; exit 1; }
grep -q "signed_in=0" second.txt
[ ! -f "$WORK/home/.local/share/Melee Unlocked/yougame-signin-other.bin" ]
if [ -n "$ISO" ]; then
  LOBBY_PROBE_ISO="$ISO" "$OUT/lobby_probe" "$WORK/game" signin party > party.txt 2>&1 || { cat party.txt; exit 1; }
  grep -q "^party: active=1" party.txt
  grep -q "after leave: active=0" party.txt
fi
echo "linux lobby against the fake site: ok"

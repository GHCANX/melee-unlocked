#!/usr/bin/env bash
# Publish the fork's game libraries as a GitHub release: tools/stagebuilder_publish.sh ARTIFACTS_DIR
# ARTIFACTS_DIR holds the stagebuilder.yml artifacts (melee_game-linux-x86_64-AVX2/, -SSE2/, melee_game-win64-AVX2/,
# -SSE2/). The release is "stagebuilder-v<VERSION>" (VERSION = upstream Melee Unlocked's); publishing again for
# the same version replaces its files. Needs GH_TOKEN and GITHUB_REPOSITORY (set in GitHub Actions).
set -euo pipefail
art=$(cd "$1" && pwd)
root=$(cd "$(dirname "$0")/.." && pwd)
ver=$(tr -d '[:space:]' < "$root/VERSION")
tag="stagebuilder-v$ver"
api=$(grep -m1 'define MU_HOST_API_VERSION' "$root/port/runtime/abi/mu_host.h" | awk '{print $3}')
commit=$(git -C "$root" rev-parse HEAD)
out=$(mktemp -d)
for d in melee_game-linux-x86_64-AVX2 melee_game-linux-x86_64-SSE2 melee_game-win64-AVX2 melee_game-win64-SSE2 \
         stagebuilder-kit-linux-x64 stagebuilder-kit-win-x64; do
  [ -d "$art/$d" ] || { echo "missing artifact $d in $art"; exit 1; }
done
pack() { # pack <artifact dir> <archive name> <kit: linux-x64 or win-x64>
  local d="$art/$1"
  [ -d "$d" ] || { echo "missing artifact $1"; exit 1; }
  local stage="$out/$2"
  mkdir -p "$stage"
  cp -r "$d"/* "$stage/"   # Linux: lib/, qt.conf and licenses/ for the Qt launcher too
  chmod +x "$stage"/melee_source* "$stage"/MeleeUnlocked 2>/dev/null || true   # artifacts lose the x bit
  # The base stage kit (overlays, data only), kept beside the game (sb_base.c joins them onto the disc stages).
  cp -r "$art/stagebuilder-kit-$3/StageBuilder" "$stage/"
  cp "$root/LICENSE" "$stage/LICENSE-GPL-3.0.txt"
  cat > "$stage/SOURCE.md" <<MD
# Melee Unlocked $ver game library with the Stage Builder

Built from [$GITHUB_REPOSITORY]($GITHUB_SERVER_URL/$GITHUB_REPOSITORY) at commit \`$commit\`
(hero88go/melee-unlocked v$ver plus the Stage Builder, see FORK.md there), host API $api.
GPL-3.0-or-later: the complete source is that commit, with its submodules.

Use it only with Melee Unlocked $ver. Copy everything in this folder into your Melee Unlocked folder (keep a copy of
the original melee_game and melee_source files): the game library replaces the install's, melee_source (Windows:
melee_source.exe; -compat zips: melee_source_compat) replaces the Source Port program with one that can send and receive Stage Builder stages online
(port/runtime/hle/sb_stage_wire.h; otherwise upstream's), the launcher (Windows: MeleeUnlockedLauncher.exe, Linux:
MeleeUnlocked, with its Qt libraries in lib/ and qt.conf) replaces the install's with one that has the "Opponent stages"
button right under the "Try the Beta lobby" button (off: a Slippi Direct opponent's custom stage is never downloaded and
the match is played on the plain stage; if the launcher updates itself, copy it again), and the StageBuilder folder goes beside
the game (VS Mode > Stage Builder uses it once to make the editor's base stage from your disc). Or start the game with
MELEE_GAME_DLL pointing at this melee_game file and keep the StageBuilder folder in the folder you start it from.
Shared stages (.sbstage files) go in Mods/StageBuilder/imports; load them from the editor's stage menu, Load stage.
MD
  (cd "$out" && zip -qr "$2.zip" "$2")
  echo "$out/$2.zip"
}
files=(
  "$(pack melee_game-linux-x86_64-AVX2 "melee_game-mu$ver-stagebuilder-linux-x86_64" linux-x64)"
  "$(pack melee_game-linux-x86_64-SSE2 "melee_game-mu$ver-stagebuilder-linux-x86_64-compat" linux-x64)"
  "$(pack melee_game-win64-AVX2 "melee_game-mu$ver-stagebuilder-win64" win-x64)"
  "$(pack melee_game-win64-SSE2 "melee_game-mu$ver-stagebuilder-win64-compat" win-x64)"
)
notes="Melee Unlocked $ver (host API $api) with the Stage Builder built in: VS Mode > Stage Builder, any stage slot, in-game .sbstage export and import (Load stage), no commands needed. The game library and the StageBuilder folder: copy both into your Melee Unlocked $ver folder (see SOURCE.md in each zip). The -compat files are for processors without AVX2. Not yet checked in game for this version unless the release says so."
if gh release view "$tag" >/dev/null 2>&1; then
  gh release upload "$tag" "${files[@]}" --clobber
else
  gh release create "$tag" "${files[@]}" --target "$commit" --title "Stage Builder for Melee Unlocked $ver" --notes "$notes" --prerelease
fi
echo "published $tag"

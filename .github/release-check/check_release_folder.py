#!/usr/bin/env python3
"""Check that one unpacked fork release folder carries every feature, before it is published.

    check_release_folder.py <release folder> <linux|windows> [<artifact folder to compare programs against>]

Fails (exit 1) and says what is missing.
"""
import hashlib, json, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
folder, kind = Path(sys.argv[1]), sys.argv[2]
art = Path(sys.argv[3]) if len(sys.argv) > 3 else None
bad, ok = [], []

def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def need(cond, what):
    (ok if cond else bad).append(what)

# Stage Builder: all 5 base stage overlays and the curated custom stages, installed and listed.
sb = folder / 'StageBuilder'
for host in ('battlefield', 'finaldestination', 'dreamland', 'yoshistory', 'fountain'):
    need((sb / f'base_{host}.overlay.dat').is_file(), f'StageBuilder/base_{host}.overlay.dat')
need((sb / 'LICENSE.md').is_file(), 'StageBuilder/LICENSE.md')
cat = sb / 'stages-catalog.json'
need(cat.is_file() and cat.read_bytes() == (ROOT / 'stages-catalog.json').read_bytes(),
     'StageBuilder/stages-catalog.json, same as the repository\'s')
for st in json.loads((ROOT / 'stages-catalog.json').read_text())['stages']:
    f = folder / 'Mods/StageBuilder/imports' / f"{st['id']}.sbstage"
    need(f.is_file() and sha(f) == st['sha256'], f'Mods/StageBuilder/imports/{st["id"]}.sbstage ({st["name"]})')
for sub in ('exports', 'imports', 'downloads'):
    need((folder / 'Mods/StageBuilder' / sub).is_dir(), f'Mods/StageBuilder/{sub}/')

# Translations: every file of lang/ as the repository has it.
for f in sorted((ROOT / 'lang').rglob('*')):
    if f.is_file():
        r = f.relative_to(ROOT)
        g = folder / r
        need(g.is_file() and g.read_bytes() == f.read_bytes(), f'{r} (translations)')

# Features compiled into the programs: look for their own text in the shipped binaries.
progs = [p for p in folder.rglob('*') if p.is_file() and not p.is_symlink() and p.suffix.lower() in ('', '.so', '.exe', '.dll')
         and p.stat().st_size > 100_000 and 'StageBuilder' not in p.parts]
def holds(text, names):
    hits = []
    forms = [text.encode(), text.encode('utf-16-le')]
    for p in progs:
        if names and not any(n in p.name for n in names): continue
        data = p.read_bytes()
        if any(x in data for x in forms): hits.append(p.name)
    return hits
launchers = ('MeleeUnlockedLauncher', 'MeleeUnlocked') if kind == 'windows' else ('MeleeUnlocked',)
checks = [
    ('Custom stages page reads stages-catalog.json (launcher)', 'stages-catalog.json', launchers),
    ('Custom stages page button (launcher)', 'Custom stages', launchers),
    ('Highlights cache (launcher)', 'highlights-cache.json', launchers),
    ('Highlights clip playback (--replay-start-frame)', '--replay-start-frame', ()),
    ('Highlights clip export (--replay-end-frame)', '--replay-end-frame', ()),
    ('custom-stage replays (game library)', 'sb_replay: played on custom stage', ('melee_game',)),
    ('Game language override (--language)', '--language', ('melee_source',)),
    ('Stage Builder in the game library', 'Stage Builder', ('melee_game',)),
    ('MP4 export (unpaced replay dump)', '--dump-unpaced', ()),
    ('MP4 export (muxing)', '--mux-video', ()),
]
if kind == 'linux':
    checks.append(('Linux launcher Leaderboard page', 'Leaderboard', ('MeleeUnlocked',)))
for what, text, names in checks:
    hits = holds(text, names)
    need(bool(hits), f'{what}: {sorted(set(hits))}')

# Windows: the fork's own programs, byte for byte as CI built them (AVX2, and SSE2 as the compat ones).
if kind == 'windows' and art:
    a, s = art / 'release-melee_game-win64-AVX2', art / 'release-melee_game-win64-SSE2'
    for name, src in (('melee_source.exe', a / 'melee_source.exe'), ('melee_game.dll', a / 'melee_game.dll'),
                      ('MeleeUnlockedLauncher.exe', a / 'MeleeUnlockedLauncher.exe'),
                      ('melee_source_compat.exe', s / 'melee_source_compat.exe'),
                      ('melee_game_compat.dll', s / 'melee_game.dll')):
        g = folder / name
        need(g.is_file() and src.is_file() and sha(g) == sha(src), f'{name} = the fork build\'s')
if kind == 'linux':
    for name in ('MeleeUnlocked', 'melee_source'):
        need((folder / name).is_file(), name)
    need((folder / 'lib').is_dir() and any((folder / 'lib').glob('libQt6*')), 'lib/libQt6* (bundled Qt)')

for w in ok: print('ok     ', w)
for w in bad: print('MISSING', w)
print(f'{folder} ({kind}): {len(ok)} ok, {len(bad)} missing')
sys.exit(1 if bad else 0)

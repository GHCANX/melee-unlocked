#!/usr/bin/env python3
"""Linux launcher renders beside the Windows launcher's captures, in one HTML page for review by eye.

Usage: compare_launcher_shots.py <linux folder> <windows folder> <out.html>

The Linux folder is `MeleeUnlocked --screenshot-pages` output (play@1x.png ...) or phase screenshots; the Windows
folder holds capture_test_client captures. Pictures pair up by page name (the part before '@', '-' or '.'), case
ignored; a page found on one side only is shown alone. Not a pixel comparison: the two launchers draw text with
different engines, so this is for a person to look at side by side (linux-launcher-qt/10-testing-and-cutover.md).
"""
import html
import os
import re
import sys
from pathlib import Path

PAGES = ('play', 'spectate', 'game', 'replays', 'stats', 'mods', 'build')


def page_of(name):
    stem = Path(name).stem.lower()
    for page in PAGES:
        if re.search(rf'(^|[-_@]){page}($|[-_@])', stem):
            return page
    return re.split(r'[@.\-]', stem, 1)[0]


def pictures(folder):
    found = {}
    for f in sorted(Path(folder).iterdir()):
        if f.suffix.lower() in ('.png', '.bmp', '.jpg', '.jpeg'):
            found.setdefault(page_of(f.name), []).append(f)
    return found


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    linux, windows, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    a, b = pictures(linux), pictures(windows)
    order = [p for p in PAGES if p in a or p in b] + sorted((set(a) | set(b)) - set(PAGES))
    rel = lambda f: html.escape(os.path.relpath(f.resolve(), out.resolve().parent))
    rows = []
    for page in order:
        cell = lambda files: ''.join(f'<figure><img src="{rel(f)}"><figcaption>{html.escape(f.name)}</figcaption></figure>'
                                     for f in files) or '<p class="none">none</p>'
        rows.append(f'<tr><th>{html.escape(page)}</th><td>{cell(a.get(page, []))}</td><td>{cell(b.get(page, []))}</td></tr>')
    out.write_text(f'''<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Launcher renders: Linux and Windows</title>
<style>body{{font:14px sans-serif;background:#111827;color:#e5e7eb;margin:16px}}table{{border-collapse:collapse;width:100%}}
th,td{{border:1px solid #374151;padding:8px;vertical-align:top}}th{{width:7em;text-align:left}}img{{max-width:100%}}
figure{{margin:0 0 8px}}figcaption{{color:#9ca3af;font-size:12px}}.none{{color:#6b7280}}</style></head><body>
<h1>Launcher renders</h1><table><tr><th>Page</th><th>Linux ({html.escape(str(linux))})</th>
<th>Windows ({html.escape(str(windows))})</th></tr>{"".join(rows)}</table></body></html>
''', encoding='utf-8')
    print(f'{out}: {len(order)} pages, {sum(map(len, a.values()))} Linux and {sum(map(len, b.values()))} Windows pictures')


if __name__ == '__main__':
    main()

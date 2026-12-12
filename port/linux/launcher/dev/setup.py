#!/usr/bin/env python3
"""Configure a launcher-only build: setup.py <build folder> [imgui|qt]. Sources are linked, never copied."""
import os, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.abspath(os.path.join(here, '..', '..', '..', '..'))
build = os.path.abspath(sys.argv[1]); ui = sys.argv[2] if len(sys.argv) > 2 else 'qt'
src = os.path.join(build, 'src')
os.makedirs(src, exist_ok=True)
for name, target in (('port', os.path.join(repo, 'port')), ('tools', os.path.join(repo, 'tools')), ('VERSION', os.path.join(repo, 'VERSION')),
                     ('CMakeLists.txt', os.path.join(here, 'CMakeLists.txt')), ('shot.cpp', os.path.join(here, 'shot.cpp')), ('mods_probe.cpp', os.path.join(here, 'mods_probe.cpp')), ('lobby_probe.cpp', os.path.join(here, 'lobby_probe.cpp')), ('replay_probe.cpp', os.path.join(here, 'replay_probe.cpp')), ('pad_probe.cpp', os.path.join(here, 'pad_probe.cpp'))):
    link = os.path.join(src, name)
    if not os.path.lexists(link): os.symlink(target, link)
subprocess.check_call(['cmake', '-S', src, '-B', os.path.join(build, 'out'), '-G', 'Ninja',
                       '-DCMAKE_BUILD_TYPE=RelWithDebInfo', '-DMELEE_LAUNCHER_UI=' + ui])

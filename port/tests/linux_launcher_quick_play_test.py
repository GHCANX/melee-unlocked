"""Exercise the built Linux launcher's window-free path with a harmless game stand-in."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

launcher = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(prefix='mu-quick-play-') as temporary:
    root = Path(temporary)
    exe = root / 'MeleeUnlocked'
    shutil.copyfile(launcher, exe)
    exe.chmod(0o755)
    disc = root / 'Melee disc with spaces.iso'
    if configured_disc := os.environ.get('MU_TEST_ISO'):
        # WSL1 can allocate the whole file when truncated. Reuse an explicitly provided
        # disc without copying it. The game stand-in never reads the disc.
        disc.symlink_to(Path(configured_disc).resolve(strict=True))
    else:
        with disc.open('wb') as file:
            file.write(b'GALE01\0\2')
            file.truncate(1_000_000_001)  # sparse test header; no game content is used
    output = root / 'game-args.txt'
    for name in ('melee_source', 'melee_source_compat'):
        path = root / name
        path.write_text('#!/bin/sh\nprintf \'%s\\n\' "$0" "$@" > "$MU_QUICK_PLAY_ARGS"\nexit 37\n')
        path.chmod(0o755)
    (root / 'Sys').mkdir()
    (root / 'Sys/codehandler.bin').write_bytes(b'test')
    (root / 'launcher.ini').write_text('iso=' + str(disc) + '\nsavereplays=1\nreplaydir=' + str(root/'Saved replays') + '\n')
    env = dict(os.environ, MU_QUICK_PLAY_ARGS=str(output), DISPLAY='', WAYLAND_DISPLAY='',
               SDL_VIDEODRIVER='invalid-for-test', SDL_AUDIODRIVER='dummy')
    result = subprocess.run([str(exe), '--play', '--frames', '1'], env=env, capture_output=True, text=True, timeout=20)
    assert result.returncode == 37, (result.returncode, result.stderr)
    args = output.read_text().splitlines()
    assert Path(args[0]).name in ('melee_source', 'melee_source_compat')
    assert args[args.index('--iso') + 1] == str(disc)
    assert args[args.index('--settings-path') + 1] == str(root/'port-settings.ini')
    assert args[args.index('--card-dir') + 1] == str(root/'User/GC/CardA')
    assert args[args.index('--replay-dir') + 1] == str(root/'Saved replays')
    assert args[-2:] == ['--frames', '1']
    result = subprocess.run([str(exe), '--play', '--iso', str(disc), '--version'], env=env,
                            capture_output=True, text=True, timeout=20)
    assert result.returncode == 37, result.stderr
    for tail in (['--iso'], ['--iso', str(root/'missing.iso')]):
        result = subprocess.run([str(exe), '--play', *tail], env=env, capture_output=True, text=True, timeout=20)
        assert result.returncode == 2 and result.stderr, (tail, result.returncode)
    # --play --mod <name>: an installed mod disc by (part of) its file name, with its own card folder.
    (root / 'Mods/Discs').mkdir(parents=True)
    mod = root / 'Mods/Discs/Akaneia.iso'
    mod.write_bytes(b'mod')
    result = subprocess.run([str(exe), '--play', '--mod', 'akaneia', '--frames', '1'], env=env, capture_output=True, text=True, timeout=20)
    assert result.returncode == 37, (result.returncode, result.stderr)
    args = output.read_text().splitlines()
    assert args[args.index('--mod-iso') + 1] == str(mod), args
    assert args[len(args) - 1 - args[::-1].index('--card-dir') + 1] == str(root/'User/GC/Mods/Akaneia'), args
    assert args[-2:] == ['--frames', '1']
    result = subprocess.run([str(exe), '--play', '--mod', 'nothing'], env=env, capture_output=True, text=True, timeout=20)
    assert result.returncode == 2 and 'Akaneia' in result.stderr, (result.returncode, result.stderr)
    # Steam Game Mode and the GUI must agree on the saved opt-in. A shell variable
    # must not silently switch a regular launcher profile onto the beta.
    beta_output = root / 'beta-env.txt'
    for name in ('melee_source', 'melee_source_compat'):
        (root / name).write_text('#!/bin/sh\nprintf "%s\\n" "${MELEE_LOBBY_BETA-unset}" "${MELEE_YOUGAME_EXTENSION-unset}" > "$MU_BETA_ENV"\nexit 37\n')
    ini = root / 'launcher.ini'
    base_ini = ini.read_text()
    for beta, extension, inherited, expected in [
        (False, None, '1', ['unset', 'unset']),
        (True, None, '1', ['1', 'unset']),
        (True, '0', '1', ['1', 'unset']),
        (False, '1', '0', ['unset', '1']),
        (True, '1', '0', ['1', '1']),
    ]:
        ini.write_text(base_ini + ('lobbybeta=1\n' if beta else '') +
                       (f'ygextension={extension}\n' if extension is not None else ''))
        beta_env = dict(env, MELEE_LOBBY_BETA=inherited, MELEE_YOUGAME_EXTENSION=inherited,
                        MU_BETA_ENV=str(beta_output))
        result = subprocess.run([str(exe), '--play'], env=beta_env, capture_output=True, text=True, timeout=20)
        assert result.returncode == 37, result.stderr
        assert beta_output.read_text().splitlines() == expected, (beta, extension, inherited, beta_output.read_text())
    ini.write_text(base_ini)
    # Restore the ordinary stub before checking executable permission restoration.
    for name in ('melee_source', 'melee_source_compat'):
        (root / name).write_text('#!/bin/sh\nprintf "%s\\n" "$0" "$@" > "$MU_QUICK_PLAY_ARGS"\nexit 37\n')
    result = subprocess.run([str(exe), '--play', '--watch-room', 'mfr01abcde29'],
                            env=env, capture_output=True, text=True, timeout=20)
    assert result.returncode == 37, result.stderr
    assert output.read_text().splitlines()[-2:] == ['--watch-room', 'mfr01abcde29']
    # An unzip tool that drops file modes: the launcher gives the game back its exec bit and starts it.
    for name in ('melee_source', 'melee_source_compat'):
        (root / name).chmod(0o644)
    result = subprocess.run([str(exe), '--play', '--frames', '1'], env=env, capture_output=True, text=True, timeout=20)
    assert result.returncode == 37, (result.returncode, result.stderr)
    assert 'had no exec permission (unzipped without file modes); made it executable' in result.stderr, result.stderr
print('PASS: --play launches without SDL/window setup, preserves saved paths and game exit status, and rejects invalid discs')

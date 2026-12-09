"""Save game manager for autocolobot.

Usage:
    python saves/manager.py list                    # list available saves
    python saves/manager.py save <name>             # save current state as <name>
    python saves/manager.py load <name>             # load save <name> into install dir
    python saves/manager.py load <name> --run       # load and run headless
    python saves/manager.py load <name> --ui        # load and run with UI
"""

import os
import sys
import shutil
import subprocess

SAVES_DIR = os.path.dirname(os.path.abspath(__file__))
AUTOCOLOBOT_ROOT = os.path.dirname(SAVES_DIR)
SAVEGAME_SRC = os.path.join(AUTOCOLOBOT_ROOT, 'savegame', 'thiago')
INSTALL_DIR = '/tmp/colobot-install'
INSTALL_SAVEGAME = os.path.join(INSTALL_DIR, 'share/games/colobot/savegame/thiago')
BIN = os.path.join(INSTALL_DIR, 'games/colobot')
DATADIR = os.path.join(INSTALL_DIR, 'share/games/colobot')

sys.path.insert(0, os.path.join(AUTOCOLOBOT_ROOT, 'src'))


def list_saves():
    print("Available saves:")
    for name in sorted(os.listdir(SAVES_DIR)):
        path = os.path.join(SAVES_DIR, name)
        if os.path.isdir(path) and name not in ('__pycache__',):
            sav = os.path.join(path, 'saveTropica3', 'data.sav')
            if os.path.exists(sav):
                size = os.path.getsize(sav)
                print(f"  {name:20s} ({size} bytes)")
            elif os.path.exists(os.path.join(path, 'data.sav')):
                size = os.path.getsize(os.path.join(path, 'data.sav'))
                print(f"  {name:20s} ({size} bytes) [flat]")
            else:
                print(f"  {name:20s} (empty)")


def save_current(name):
    dest = os.path.join(SAVES_DIR, name)
    os.makedirs(dest, exist_ok=True)
    # Copy from install dir (has the actual running state)
    if os.path.exists(INSTALL_SAVEGAME):
        shutil.copytree(os.path.join(INSTALL_SAVEGAME, 'saveTropica3'),
                       os.path.join(dest, 'saveTropica3'),
                       dirs_exist_ok=True)
    # Also copy program source files
    prog_dir = os.path.join(SAVEGAME_SRC, 'program')
    if os.path.exists(prog_dir):
        for f in os.listdir(prog_dir):
            shutil.copy2(os.path.join(prog_dir, f), dest)
    print(f"Saved current state as '{name}'")


def load_save(name):
    src = os.path.join(SAVES_DIR, name)
    if not os.path.exists(src):
        print(f"Save '{name}' not found")
        sys.exit(1)

    # Install save to runtime dir
    os.makedirs(INSTALL_SAVEGAME, exist_ok=True)
    sav_dir = os.path.join(src, 'saveTropica3')
    if os.path.exists(sav_dir):
        shutil.copytree(sav_dir,
                       os.path.join(INSTALL_SAVEGAME, 'saveTropica3'),
                       dirs_exist_ok=True)

    # Sync program files (l.txt, b.txt) from workspace
    import hypothesis
    s = hypothesis.current()[0]
    hypothesis.write_settings(s, os.path.join(INSTALL_SAVEGAME, 'saveTropica3/prog002002.txt'))
    for src_name, dest_name in [('l.txt', 'prog002003.txt'), ('b.txt', 'prog003002.txt')]:
        src_path = os.path.join(SAVEGAME_SRC, 'program', src_name)
        if os.path.exists(src_path):
            shutil.copy2(src_path, os.path.join(INSTALL_SAVEGAME, 'saveTropica3', dest_name))

    print(f"Loaded save '{name}'")


def run_game(headless=True, timeout=300):
    import display  # src/ (sys.path above): UI is fullscreen at the native mode, never a mode change
    cmd = [BIN, '--datadir', DATADIR, '--loglevel', 'info', '--runscene', 'missions303']
    cmd += display.colobot_mode_args(ui=not headless)
    print(f"Running: {' '.join(cmd)}")
    # COLOBOT_AUTOCOLOBOT=1: autocolobot mode (the volcano save, the autonomous battle); without it the
    # engine (since 2026-12-09) plays the stock game. Older binaries ignore it.
    subprocess.run(cmd, timeout=timeout, env=dict(os.environ, COLOBOT_AUTOCOLOBOT='1'))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(0)

    action = sys.argv[1]
    if action == 'list':
        list_saves()
    elif action == 'save' and len(sys.argv) >= 3:
        save_current(sys.argv[2])
    elif action == 'load' and len(sys.argv) >= 3:
        load_save(sys.argv[2])
        if '--run' in sys.argv:
            run_game(headless=True)
        elif '--ui' in sys.argv:
            run_game(headless=False)
    else:
        print(__doc__)

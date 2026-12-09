"""Runs colobot game automatically."""

import getpass
import os
import subprocess
import shutil
import socket
import sys
import time

import display
import hypothesis
import parse


HELP = """
> python auto.py <options> #runs

Options (can be combined):
    help: this.
    run: run '#runs' sessions (all strategies).
    random: run '#runs' games with strategies picked at random.
    tournament: run '#runs' games per strategy then mutate top performers.
    ui: if present, enables the UI.
    record: record each game as a video (requires ffmpeg, implies ui).
    clean: resets to the default state (game configuration, scripts, etc).
"""

VIDEO_DIR = os.path.join(parse.LOGS_ROOT, 'videos')

LOG_DIR = os.path.join(parse.LOGS_ROOT, 'runlogs')
BIN_PATH = os.path.join(parse.COLOBOT_INSTALL, 'games/colobot')
SAVEGAME_DIR = os.path.join(parse.COLOBOT_INSTALL, 'share/games/colobot/savegame')
AI_SCRIPTS_DIR = os.path.join(parse.COLOBOT_INSTALL, 'share/games/colobot/ai')
ML_SETTINGS_OUT = 'saveTropica3/prog002002.txt'
SETTINGS_FILE = os.path.join('/home', os.environ['USER'],
                             '.local/share/colobot/colobot.ini')


def record_game(gid, game_fn):
    """Wrap game_fn with ffmpeg screen capture. Returns after game ends."""
    os.makedirs(VIDEO_DIR, exist_ok=True)
    video_path = os.path.join(VIDEO_DIR, gid + '.mp4')
    x_display = os.environ.get('DISPLAY', ':0')
    # The game is fullscreen at the native mode (display.py), so grab the whole screen.
    ffmpeg_cmd = [
        'ffmpeg', '-y',
        '-f', 'x11grab',
        '-r', '30',
        '-s', display.current_resolution(x_display),
        '-i', x_display,
        '-c:v', 'libx264',
        '-preset', 'ultrafast',
        '-crf', '28',
        video_path,
    ]
    print('*** Recording to: %s' % video_path)
    rec = subprocess.Popen(ffmpeg_cmd, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
    try:
        game_fn()
    finally:
        rec.terminate()
        rec.wait()
    print('*** Video saved: %s' % video_path)


GAME_LOCK = os.environ.get('COLOBOT_LOCK', '/tmp/autocolobot-colobot.lock')
_game_lock_fd = None


def require_no_colobot():
    """Refuse to start a game while any colobot process runs on this machine.

    Concurrent games share CPU and change frame time, which contaminates results. Shares the
    machine-wide lock with run_volcano.sh (held until this process exits), then checks pgrep before
    every game.
    """
    global _game_lock_fd
    import fcntl
    if _game_lock_fd is None:
        _game_lock_fd = open(GAME_LOCK, 'a')
        try:
            fcntl.flock(_game_lock_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            sys.exit('another batch holds %s; refusing to start a game' % GAME_LOCK)
    pids = subprocess.run(['pgrep', '-x', 'colobot'], capture_output=True, text=True).stdout.split()
    if pids:
        sys.exit('colobot already running (pid %s); refusing to start a game' % ' '.join(pids))


def game(ui, out, timeout_secs=3600):
    """Execute a game."""
    require_no_colobot()
    # Remove the generate settings file before every game. I seem to be getting
    # better results running on docker with the UI with this.
    if os.path.exists(SETTINGS_FILE):
        os.remove(SETTINGS_FILE)

    timed_out = False
#    GetLogger()->Message("  -graphics           changes graphics device (one of: default, auto, opengl, gl14, gl21, gl33\n");
#    GetLogger()->Message("  -glversion          sets OpenGL context version to use (either default or version in format #.#)\n");
#    GetLogger()->Message("  -glprofile          sets OpenGL context profile to use (one of: default, core, compatibility, opengles)\n");

    #cmd_list = [BIN_PATH, '--loglevel', 'debug', '--runscene', 'missions303', '--debug', 'all']
    cmd_list = [BIN_PATH, '--datadir', os.path.join(parse.COLOBOT_INSTALL, 'share/games/colobot'), '--loglevel', 'info', '--runscene', 'missions303']
    #cmd_list = [BIN_PATH, '--loglevel', 'info', '--runscene', 'missions303', '--graphics', 'gl14']
    # UI: fullscreen at the display's native mode, so the mode never changes; else headless.
    cmd_list += display.colobot_mode_args(ui)
    start = time.time()
    # COLOBOT_AUTOCOLOBOT=1: autocolobot mode (the volcano save, the autonomous battle, quit at the end);
    # without it the engine (since 2026-12-09) plays the stock game. Older binaries ignore it.
    p = subprocess.Popen(cmd_list,
                         env=dict(os.environ, COLOBOT_AUTOCOLOBOT='1'),
                         universal_newlines=True,
                         bufsize=1,
                         stderr=subprocess.PIPE,
                         encoding="ISO-8859-1")

    while p.returncode == None:
        stderr = None
        try:
            # TODO: this is *still* not working as expected. :(
            # I'm not getting the partial stderr, so the shortcuts below
            # are not triggering.
            _, stderr = p.communicate(timeout=30)
            print('*** partial stderr: %s', stderr)
        except subprocess.TimeoutExpired:
            run_time = time.time() - start
            if run_time > timeout_secs:
                p.kill()
                _, stderr = p.communicate()
                timed_out = True
            else:
                print('RUNNING: run time: %.2f seconds' % run_time)
        if stderr:
            for line in stderr.split("\n"):
                if out:
                    out.write('%s\n' % line)
                if ' | ' in line or ' bots built.' in line:
                    print(line)
                if 'GAME LOST' in line or 'GAME WON' in line:
                    print(line)

    run_time = time.time() - start
    if timed_out:
        print('TIME DOUT: runtime: %.2f seconds' % run_time)
        out.write('TIMEDOUT: %.2f seconds' % run_time)
    else:
        print('DONE: runtime: %.2f seconds' % run_time)
        out.write('DONE: %.2f seconds' % run_time)


def run(s, i, stamp, ui, record=False):
    install_program()
    hypothesis.write_settings(s, savegame_fullpath(ML_SETTINGS_OUT))
    gid = '%s-game%d-%s-%s.out' % (s[0], i, stamp, socket.gethostname())
    outfname = os.path.join(LOG_DIR, gid)
    print('\n*** Game ID: %s' % gid)
    with open(outfname, 'w') as f:
        if record:
            record_game(gid, lambda: game(ui=True, out=f))
        else:
            game(ui=ui, out=f)
    with open(outfname, 'r') as f:
        g, k, _, _, _ = parse.colobotout(gid, f.readlines())
        parse.display(g.ml_settings, g, k)


def savegame_fullpath(relative_path):
    return os.path.join(SAVEGAME_DIR, 'thiago/', relative_path)


def install_program():
    try:
        shutil.rmtree(SAVEGAME_DIR)
    except FileNotFoundError:
        pass
    shutil.copytree(os.path.join(parse.AUTOCOLOBOT_ROOT, 'savegame'), SAVEGAME_DIR)

    shutil.rmtree(AI_SCRIPTS_DIR)
    shutil.copytree(os.path.join(parse.AUTOCOLOBOT_ROOT, 'colobot/data/ai'), AI_SCRIPTS_DIR)

    required_savegame_dir = savegame_fullpath('saveTropica3/')
    if not os.path.isdir(required_savegame_dir):
        print("ERROR: Unable to run a game, requires savegame data in '%s'" % required_savegame_dir)
        sys.exit(-1)

    # For some reason the UI rendering was getting hosed when overriding
    # settings this way. I really wanted to disable autosave and pause on
    # focus lost, so I disabled those in code.
    #
    # user = os.environ['USER']
    # settings_root = os.path.join('/home', user, '.local/share/colobot/')
    # os.makedirs(settings_root, exist_ok=True)
    # shutil.copyfile(os.path.join(parse.AUTOCOLOBOT_ROOT, 'colobot.ini'),
    #          os.path.join(settings_root, 'colobot.ini'))
    shutil.copyfile(savegame_fullpath('program/ml.txt'),
                    savegame_fullpath(ML_SETTINGS_OUT))
    shutil.copyfile(savegame_fullpath('program/l.txt'),
                    savegame_fullpath('saveTropica3/prog002003.txt'))
    shutil.copyfile(savegame_fullpath('program/m.txt'),
                    savegame_fullpath('saveTropica3/prog002004.txt'))
    shutil.copyfile(savegame_fullpath('program/b.txt'),
                    savegame_fullpath('saveTropica3/prog003002.txt'))


def get_stamp():
    """Returns unique stamp based on current time."""
    return time.strftime('%Y%m%d%H%M%S')


if __name__ == '__main__':
    if 'help' in sys.argv:
        print(HELP)
        sys.exit(0)

    if len(sys.argv) < 3:
        print(HELP)
        sys.exit(-1)

    OPTIONS = sys.argv[1:-1]
    N_RUNS = int(sys.argv[-1])
    UI = 'ui' in OPTIONS or 'record' in OPTIONS
    RECORD = 'record' in OPTIONS

    if 'run' in OPTIONS:
        run_number = 0
        for h in hypothesis.current():
            for run_number in range(N_RUNS):
                run_number += 1
                print('*********** Running game %d' % run_number)
                run(h, run_number, get_stamp(), ui=UI, record=RECORD)

    if 'random' in OPTIONS:
        for run_number in range(N_RUNS):
            print('*********** Running game %d' % run_number)
            game_id = get_stamp()
            h = hypothesis.random_hypothesis(game_id)
            run(h, run_number, game_id, ui=UI, record=RECORD)

    if 'fill' in OPTIONS:
        previous_hyps = []
        with open(os.path.join(parse.AUTOCOLOBOT_ROOT, 'data.csv'), 'r') as f:
            for l in f.readlines()[1:]:
                parts = l.split(',')
                num_games = int(parts[16])
                for _ in range(num_games, N_RUNS):
                    previous_hyps.append(hypothesis.strlist_to_tuple(parts[0:16]))
        run_number = 0
        for h in previous_hyps:
            run_number += 1
            print('*********** Running fill game %d' % run_number)
            run(h, run_number, get_stamp(), ui=UI, record=RECORD)

    if 'comp' in OPTIONS:
        previous_hyps = []
        with open(os.path.join(parse.AUTOCOLOBOT_ROOT, 'data.csv'), 'r') as f:
            for l in f.readlines()[1:]:
                parts = l.split(',')
                win_ratio = float(parts[17])
                if win_ratio < 70:
                    continue
                for _ in range(N_RUNS):
                    previous_hyps.append(hypothesis.strlist_to_tuple(parts[0:16]))
        run_number = 0
        for h in previous_hyps:
            run_number += 1
            print('*********** Running comp game %d' % run_number)
            run(h, run_number, get_stamp(), ui=UI, record=RECORD)

    if 'tournament' in OPTIONS:
        # Run N_RUNS games per hypothesis, then mutate the best performers.
        import csv, os
        stamp = get_stamp()
        scores = {}  # name -> list of win booleans

        print('*** Tournament mode: %d runs per hypothesis' % N_RUNS)
        for h in hypothesis.current():
            scores[h[0]] = []
            for run_number in range(1, N_RUNS + 1):
                print('*********** Tournament: %s game %d' % (h[0], run_number))
                run(h, run_number, stamp, ui='ui' in OPTIONS)
                # Parse latest log to get win result
                latest = sorted([
                    f for f in os.listdir(LOG_DIR) if f.startswith(h[0])
                ])[-1]
                with open(os.path.join(LOG_DIR, latest)) as f:
                    g, k, _, _, _ = parse.colobotout(latest, f.readlines())
                scores[h[0]].append(g.win)

            wins = sum(scores[h[0]])
            total = len(scores[h[0]])
            print('*** %s: %d/%d wins (%.1f%%)' % (h[0], wins, total, 100*wins/max(total,1)))

        # Mutate top performers (>50% win rate)
        top = [h for h in hypothesis.current()
               if scores[h[0]] and sum(scores[h[0]])/len(scores[h[0]]) > 0.5]
        print('*** Mutating %d top performers' % len(top))
        for h in top:
            for mutation in range(3):
                mutated = hypothesis.mutate(h)
                for run_number in range(1, N_RUNS + 1):
                    print('*** Mutant %d game %d' % (mutation, run_number))
                    run(mutated, run_number, stamp, ui='ui' in OPTIONS)
